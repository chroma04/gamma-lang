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
typedef struct gm_cs3cuou245tr5f { _Bool f0; _Bool f1; _Bool f2; } gm_cs3cuou245tr5f;
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { unsigned __int128 f0; uint8_t f1; uint8_t pe[15]; } gm_t9p38b040grms;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
_Static_assert(sizeof(gm_cs3cuou245tr5f) == 3 && _Alignof(gm_cs3cuou245tr5f) == 1 && offsetof(gm_cs3cuou245tr5f, f0) == 0 && offsetof(gm_cs3cuou245tr5f, f1) == 1 && offsetof(gm_cs3cuou245tr5f, f2) == 2, "layout of `Restr`");
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; } gm_t0am46iohlpol;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tl874t2atnlh3 v1; } f1; } gm_t0u0j6voh3loe;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; gm_t9qkh0rsooc8d f4; } gm_t724v60om7sh5;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; } gm_t8d5d2ep1fo6t;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
_Static_assert(sizeof(gm_t9p38b040grms) == 32 && _Alignof(gm_t9p38b040grms) == 16 && offsetof(gm_t9p38b040grms, f0) == 0 && offsetof(gm_t9p38b040grms, f1) == 16, "layout of `?u128`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t f1; } gm_taari1s0m51a7;
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tbgd14esf0jvi;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; gm_t9qkh0rsooc8d f4; gm_t9qkh0rsooc8d f5; gm_t9qkh0rsooc8d f6; gm_t9qkh0rsooc8d f7; gm_t9qkh0rsooc8d f8; gm_t9qkh0rsooc8d f9; } gm_tfh78knfg7urq;
typedef struct { gm_tl874t2atnlh3 f0; uint32_t f1; uint32_t f2; uint8_t p3[4]; gm_b16_8 f3; } gm_tfsuoomh8f1m3;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { void * f0; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tiacef8jroje2;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { uint64_t f0; uint32_t f1; uint8_t p2[4]; gm_tf5srh4mp4b3i f2; uint64_t f3; uint32_t f4; uint8_t p5[4]; uint64_t f5; gm_toh0ootodhjue f6; uint8_t pe[5]; } gm_tjhb0nuou5gid;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; gm_t9qkh0rsooc8d f4; gm_t9qkh0rsooc8d f5; gm_t9qkh0rsooc8d f6; gm_t9qkh0rsooc8d f7; gm_t9qkh0rsooc8d f8; gm_t9qkh0rsooc8d f9; gm_t9qkh0rsooc8d f10; gm_t9qkh0rsooc8d f11; gm_t9qkh0rsooc8d f12; gm_t9qkh0rsooc8d f13; gm_t9qkh0rsooc8d f14; gm_t9qkh0rsooc8d f15; gm_t9qkh0rsooc8d f16; gm_t9qkh0rsooc8d f17; gm_t9qkh0rsooc8d f18; } gm_tu2mo529dbflm;
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; gm_t9qkh0rsooc8d f3; uint8_t p4[7]; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tv2uf4leil5hq;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0am46iohlpol) == 2 && _Alignof(gm_t0am46iohlpol) == 1 && offsetof(gm_t0am46iohlpol, f0) == 0 && offsetof(gm_t0am46iohlpol, f1) == 1, "layout of `(Command, Command)`");
_Static_assert(sizeof(gm_t0u0j6voh3loe) == 16 && _Alignof(gm_t0u0j6voh3loe) == 4 && offsetof(gm_t0u0j6voh3loe, f0) == 0 && offsetof(gm_t0u0j6voh3loe, f1) == 4, "layout of `Abort!Span`");
typedef struct { gm_tbgd14esf0jvi a[2]; } gm_t0vh9i8m50f41;
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_t9qkh0rsooc8d v1; void * v2; void * v3; gm_tibupt4dmcqai v4; gm_b16_8 v5; gm_b16_8 v6; gm_t9qkh0rsooc8d v7; } f1; } gm_t3fcbuehh3bs2;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v1; } f1; } gm_t4jn8fl3lmk5k;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t724v60om7sh5) == 5 && _Alignof(gm_t724v60om7sh5) == 1 && offsetof(gm_t724v60om7sh5, f0) == 0 && offsetof(gm_t724v60om7sh5, f1) == 1 && offsetof(gm_t724v60om7sh5, f2) == 2 && offsetof(gm_t724v60om7sh5, f3) == 3 && offsetof(gm_t724v60om7sh5, f4) == 4, "layout of `(Keyword, Keyword, Keyword, Keyword, Keyword)`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_t8d5d2ep1fo6t) == 4 && _Alignof(gm_t8d5d2ep1fo6t) == 1 && offsetof(gm_t8d5d2ep1fo6t, f0) == 0 && offsetof(gm_t8d5d2ep1fo6t, f1) == 1 && offsetof(gm_t8d5d2ep1fo6t, f2) == 2 && offsetof(gm_t8d5d2ep1fo6t, f3) == 3, "layout of `(Punct, Punct, Punct, Punct)`");
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
typedef struct { gm_ts6oqppjh0ba3 f0; gm_ts6oqppjh0ba3 f1; } gm_t9ldr1q5hn9fq;
typedef struct { gm_tfsuoomh8f1m3 f0; uint8_t f1; uint8_t pe[7]; } gm_ta8ukqal7r82a;
_Static_assert(sizeof(gm_taari1s0m51a7) == 2 && _Alignof(gm_taari1s0m51a7) == 1 && offsetof(gm_taari1s0m51a7, f0) == 0 && offsetof(gm_taari1s0m51a7, f1) == 1, "layout of `?UnOp`");
typedef struct { void * f0; gm_th2lqbo77pvsc f1; } gm_tagc77imt2chm;
typedef struct { gm_b16_8 f0; gm_tv2uf4leil5hq f1; } gm_taiafe1jasg4m;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tfh78knfg7urq) == 10 && _Alignof(gm_tfh78knfg7urq) == 1 && offsetof(gm_tfh78knfg7urq, f0) == 0 && offsetof(gm_tfh78knfg7urq, f1) == 1 && offsetof(gm_tfh78knfg7urq, f2) == 2 && offsetof(gm_tfh78knfg7urq, f3) == 3 && offsetof(gm_tfh78knfg7urq, f4) == 4 && offsetof(gm_tfh78knfg7urq, f5) == 5 && offsetof(gm_tfh78knfg7urq, f6) == 6 && offsetof(gm_tfh78knfg7urq, f7) == 7 && offsetof(gm_tfh78knfg7urq, f8) == 8 && offsetof(gm_tfh78knfg7urq, f9) == 9, "layout of `(Punct, Punct, Punct, Punct, Punct, Punct, Punct, Punct, Punct, Punct)`");
_Static_assert(sizeof(gm_tfsuoomh8f1m3) == 40 && _Alignof(gm_tfsuoomh8f1m3) == 8 && offsetof(gm_tfsuoomh8f1m3, f0) == 0 && offsetof(gm_tfsuoomh8f1m3, f1) == 12 && offsetof(gm_tfsuoomh8f1m3, f2) == 16 && offsetof(gm_tfsuoomh8f1m3, f3) == 24, "layout of `AmbiguousTry`");
typedef struct { void * f0; gm_th2lqbo77pvsc f1; gm_b16_8 f2; gm_b16_8 f3; gm_tl874t2atnlh3 f4; uint8_t pe[4]; } gm_tg8732ngbnf0p;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_th2lqbo77pvsc v1; } f1; } gm_thk954m1ol1ig;
_Static_assert(sizeof(gm_tiacef8jroje2) == 40 && _Alignof(gm_tiacef8jroje2) == 8 && offsetof(gm_tiacef8jroje2, f0) == 0 && offsetof(gm_tiacef8jroje2, f1) == 8 && offsetof(gm_tiacef8jroje2, f2) == 24, "layout of `MatchExpr`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
typedef struct { gm_th2lqbo77pvsc f0; gm_b16_8 f1; gm_b16_8 f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_tj7j8jssama8n;
_Static_assert(sizeof(gm_tjhb0nuou5gid) == 64 && _Alignof(gm_tjhb0nuou5gid) == 8 && offsetof(gm_tjhb0nuou5gid, f0) == 0 && offsetof(gm_tjhb0nuou5gid, f1) == 8 && offsetof(gm_tjhb0nuou5gid, f2) == 16 && offsetof(gm_tjhb0nuou5gid, f3) == 32 && offsetof(gm_tjhb0nuou5gid, f4) == 40 && offsetof(gm_tjhb0nuou5gid, f5) == 48 && offsetof(gm_tjhb0nuou5gid, f6) == 56, "layout of `Snapshot`");
typedef struct { uint8_t f0; union { gm_ts6oqppjh0ba3 v0; } f1; } gm_tjsp7bhdn2e8j;
typedef struct { gm_b16_8 f0; gm_trqfvmjtt4sij f1; } gm_tl7hpf5nlilqq;
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t79rbdv4rafe5 v1; } f1; } gm_toc4mrkn2e7o9;
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t f1; } gm_tt7vn9ehj0acr;
_Static_assert(sizeof(gm_tu2mo529dbflm) == 19 && _Alignof(gm_tu2mo529dbflm) == 1 && offsetof(gm_tu2mo529dbflm, f0) == 0 && offsetof(gm_tu2mo529dbflm, f1) == 1 && offsetof(gm_tu2mo529dbflm, f2) == 2 && offsetof(gm_tu2mo529dbflm, f3) == 3 && offsetof(gm_tu2mo529dbflm, f4) == 4 && offsetof(gm_tu2mo529dbflm, f5) == 5 && offsetof(gm_tu2mo529dbflm, f6) == 6 && offsetof(gm_tu2mo529dbflm, f7) == 7 && offsetof(gm_tu2mo529dbflm, f8) == 8 && offsetof(gm_tu2mo529dbflm, f9) == 9 && offsetof(gm_tu2mo529dbflm, f10) == 10 && offsetof(gm_tu2mo529dbflm, f11) == 11 && offsetof(gm_tu2mo529dbflm, f12) == 12 && offsetof(gm_tu2mo529dbflm, f13) == 13 && offsetof(gm_tu2mo529dbflm, f14) == 14 && offsetof(gm_tu2mo529dbflm, f15) == 15 && offsetof(gm_tu2mo529dbflm, f16) == 16 && offsetof(gm_tu2mo529dbflm, f17) == 17 && offsetof(gm_tu2mo529dbflm, f18) == 18, "layout of `(Keyword, Keyword, Keyword, Keyword, Keyword, Keyword, Keyword, Keyword, Keyword, Keyword, Keyword, Keyword, Keyword, Keyword, Keyword, Keyword, Keyword, Keyword, Keyword)`");
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
_Static_assert(sizeof(gm_tv2uf4leil5hq) == 64 && _Alignof(gm_tv2uf4leil5hq) == 8 && offsetof(gm_tv2uf4leil5hq, f0) == 0 && offsetof(gm_tv2uf4leil5hq, f1) == 8 && offsetof(gm_tv2uf4leil5hq, f2) == 24 && offsetof(gm_tv2uf4leil5hq, f3) == 32 && offsetof(gm_tv2uf4leil5hq, f4) == 40 && offsetof(gm_tv2uf4leil5hq, f5) == 48, "layout of `Binding`");
_Static_assert(sizeof(gm_t0vh9i8m50f41) == 64 && _Alignof(gm_t0vh9i8m50f41) == 8 && offsetof(gm_t0vh9i8m50f41, a) == 0, "layout of `[2]Edit`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t3fcbuehh3bs2) == 32 && _Alignof(gm_t3fcbuehh3bs2) == 8 && offsetof(gm_t3fcbuehh3bs2, f0) == 0 && offsetof(gm_t3fcbuehh3bs2, f1) == 8, "layout of `TokenKind`");
typedef struct { gm_t3fcbuehh3bs2 f0; gm_t3fcbuehh3bs2 f1; gm_t3fcbuehh3bs2 f2; } gm_t41cj6gvba3r8;
typedef struct { gm_t1s75i08qtptd f0; gm_t08olq97rscn3 f1; gm_t79rbdv4rafe5 f2; } gm_t43d6nbdfap6p;
typedef struct { gm_b16_8 f0; gm_tjsp7bhdn2e8j f1; uint8_t p2[5]; void * f2; } gm_t4d1qrgh0vnq1;
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_t4jn8fl3lmk5k) == 40 && _Alignof(gm_t4jn8fl3lmk5k) == 8 && offsetof(gm_t4jn8fl3lmk5k, f0) == 0 && offsetof(gm_t4jn8fl3lmk5k, f1) == 8, "layout of `Abort!Ident`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; void * v1; gm_tlcl4u558l6p5 v2; void * v3; void * v4; void * v5; gm_tagc77imt2chm v6; gm_b16_8 v7; } f1; } gm_t672h5ilhuiqu;
typedef struct { gm_t3fcbuehh3bs2 f0; gm_t3fcbuehh3bs2 f1; gm_t3fcbuehh3bs2 f2; gm_t3fcbuehh3bs2 f3; } gm_t72hb7duiv9b4;
_Static_assert(sizeof(gm_t9ldr1q5hn9fq) == 4 && _Alignof(gm_t9ldr1q5hn9fq) == 1 && offsetof(gm_t9ldr1q5hn9fq, f0) == 0 && offsetof(gm_t9ldr1q5hn9fq, f1) == 2, "layout of `(BinOp, BinOp)`");
_Static_assert(sizeof(gm_ta8ukqal7r82a) == 48 && _Alignof(gm_ta8ukqal7r82a) == 8 && offsetof(gm_ta8ukqal7r82a, f0) == 0 && offsetof(gm_ta8ukqal7r82a, f1) == 40, "layout of `?AmbiguousTry`");
_Static_assert(sizeof(gm_tagc77imt2chm) == 32 && _Alignof(gm_tagc77imt2chm) == 8 && offsetof(gm_tagc77imt2chm, f0) == 0 && offsetof(gm_tagc77imt2chm, f1) == 8, "layout of `PathPattern`");
_Static_assert(sizeof(gm_taiafe1jasg4m) == 80 && _Alignof(gm_taiafe1jasg4m) == 8 && offsetof(gm_taiafe1jasg4m, f0) == 0 && offsetof(gm_taiafe1jasg4m, f1) == 16, "layout of `(attrs: []Attribute, binding: Binding)`");
typedef struct { gm_t3fcbuehh3bs2 f0; gm_t3fcbuehh3bs2 f1; gm_t3fcbuehh3bs2 f2; gm_t3fcbuehh3bs2 f3; gm_t3fcbuehh3bs2 f4; } gm_tak1k6bk5qcen;
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
_Static_assert(sizeof(gm_tg8732ngbnf0p) == 80 && _Alignof(gm_tg8732ngbnf0p) == 8 && offsetof(gm_tg8732ngbnf0p, f0) == 0 && offsetof(gm_tg8732ngbnf0p, f1) == 8 && offsetof(gm_tg8732ngbnf0p, f2) == 32 && offsetof(gm_tg8732ngbnf0p, f3) == 48 && offsetof(gm_tg8732ngbnf0p, f4) == 64, "layout of `UnionLit`");
_Static_assert(sizeof(gm_thk954m1ol1ig) == 32 && _Alignof(gm_thk954m1ol1ig) == 8 && offsetof(gm_thk954m1ol1ig, f0) == 0 && offsetof(gm_thk954m1ol1ig, f1) == 8, "layout of `Abort!?[]Expr`");
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
_Static_assert(sizeof(gm_tj7j8jssama8n) == 72 && _Alignof(gm_tj7j8jssama8n) == 8 && offsetof(gm_tj7j8jssama8n, f0) == 0 && offsetof(gm_tj7j8jssama8n, f1) == 24 && offsetof(gm_tj7j8jssama8n, f2) == 40 && offsetof(gm_tj7j8jssama8n, f3) == 56, "layout of `StructLit`");
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
_Static_assert(sizeof(gm_tjsp7bhdn2e8j) == 3 && _Alignof(gm_tjsp7bhdn2e8j) == 1 && offsetof(gm_tjsp7bhdn2e8j, f0) == 0 && offsetof(gm_tjsp7bhdn2e8j, f1) == 1, "layout of `AssignOp`");
_Static_assert(sizeof(gm_tl7hpf5nlilqq) == 56 && _Alignof(gm_tl7hpf5nlilqq) == 8 && offsetof(gm_tl7hpf5nlilqq, f0) == 0 && offsetof(gm_tl7hpf5nlilqq, f1) == 16, "layout of `Fix`");
typedef struct { gm_t3fcbuehh3bs2 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tm4pc0emhrv1g;
_Static_assert(sizeof(gm_toc4mrkn2e7o9) == 48 && _Alignof(gm_toc4mrkn2e7o9) == 8 && offsetof(gm_toc4mrkn2e7o9, f0) == 0 && offsetof(gm_toc4mrkn2e7o9, f1) == 8, "layout of `Abort!Block`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_tt7vn9ehj0acr) == 3 && _Alignof(gm_tt7vn9ehj0acr) == 1 && offsetof(gm_tt7vn9ehj0acr, f0) == 0 && offsetof(gm_tt7vn9ehj0acr, f1) == 2, "layout of `?BinOp`");
_Static_assert(sizeof(gm_t41cj6gvba3r8) == 96 && _Alignof(gm_t41cj6gvba3r8) == 8 && offsetof(gm_t41cj6gvba3r8, f0) == 0 && offsetof(gm_t41cj6gvba3r8, f1) == 32 && offsetof(gm_t41cj6gvba3r8, f2) == 64, "layout of `(TokenKind, TokenKind, TokenKind)`");
_Static_assert(sizeof(gm_t43d6nbdfap6p) == 112 && _Alignof(gm_t43d6nbdfap6p) == 8 && offsetof(gm_t43d6nbdfap6p, f0) == 0 && offsetof(gm_t43d6nbdfap6p, f1) == 40 && offsetof(gm_t43d6nbdfap6p, f2) == 72, "layout of `WhileStmt`");
_Static_assert(sizeof(gm_t4d1qrgh0vnq1) == 32 && _Alignof(gm_t4d1qrgh0vnq1) == 8 && offsetof(gm_t4d1qrgh0vnq1, f0) == 0 && offsetof(gm_t4d1qrgh0vnq1, f1) == 16 && offsetof(gm_t4d1qrgh0vnq1, f2) == 24, "layout of `(places: []Expr, op: AssignOp, value: ^Expr)`");
_Static_assert(sizeof(gm_t672h5ilhuiqu) == 40 && _Alignof(gm_t672h5ilhuiqu) == 8 && offsetof(gm_t672h5ilhuiqu, f0) == 0 && offsetof(gm_t672h5ilhuiqu, f1) == 8, "layout of `PatternKind`");
_Static_assert(sizeof(gm_t72hb7duiv9b4) == 128 && _Alignof(gm_t72hb7duiv9b4) == 8 && offsetof(gm_t72hb7duiv9b4, f0) == 0 && offsetof(gm_t72hb7duiv9b4, f1) == 32 && offsetof(gm_t72hb7duiv9b4, f2) == 64 && offsetof(gm_t72hb7duiv9b4, f3) == 96, "layout of `(TokenKind, TokenKind, TokenKind, TokenKind)`");
_Static_assert(sizeof(gm_tak1k6bk5qcen) == 160 && _Alignof(gm_tak1k6bk5qcen) == 8 && offsetof(gm_tak1k6bk5qcen, f0) == 0 && offsetof(gm_tak1k6bk5qcen, f1) == 32 && offsetof(gm_tak1k6bk5qcen, f2) == 64 && offsetof(gm_tak1k6bk5qcen, f3) == 96 && offsetof(gm_tak1k6bk5qcen, f4) == 128, "layout of `(TokenKind, TokenKind, TokenKind, TokenKind, TokenKind)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_t672h5ilhuiqu f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tchftectkig9o;
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tjmgfr376jbv2 v11; void * v12; gm_t3mf58gv9kf3n v13; void * v14; gm_tlljg61a2ctgq v15; gm_t3mf58gv9kf3n v16; gm_tao63pk3r18v5 v17; gm_tioie2ju3q4ul v18; gm_tupk62cr6lbdu v19; void * v20; gm_tgtub0v94d5u5 v21; gm_tgtub0v94d5u5 v22; gm_tgtub0v94d5u5 v23; gm_t3mf58gv9kf3n v24; gm_t3mf58gv9kf3n v25; void * v26; void * v27; void * v28; void * v29; void * v30; gm_tpe1hv3fekn05 v31; void * v32; void * v33; gm_tibupt4dmcqai v34; void * v35; void * v36; void * v37; void * v38; void * v39; gm_t79rbdv4rafe5 v40; void * v41; gm_tchr52g0ema53 v42; gm_t1s75i08qtptd v43; gm_t3mf58gv9kf3n v44; gm_tet9guhev5r4u v45; } f1; } gm_tgred596vnmpr;
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_tm4pc0emhrv1g) == 48 && _Alignof(gm_tm4pc0emhrv1g) == 8 && offsetof(gm_tm4pc0emhrv1g, f0) == 0 && offsetof(gm_tm4pc0emhrv1g, f1) == 32, "layout of `Token`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tgred596vnmpr f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t5si4verbkncp;
_Static_assert(sizeof(gm_tchftectkig9o) == 64 && _Alignof(gm_tchftectkig9o) == 8 && offsetof(gm_tchftectkig9o, f0) == 0 && offsetof(gm_tchftectkig9o, f1) == 8 && offsetof(gm_tchftectkig9o, f2) == 48, "layout of `Pattern`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tchftectkig9o v1; } f1; } gm_tdr614s65srq8;
typedef struct { gm_tchftectkig9o f0; void * f1; void * f2; } gm_te9h6095edflt;
_Static_assert(sizeof(gm_tgred596vnmpr) == 72 && _Alignof(gm_tgred596vnmpr) == 8 && offsetof(gm_tgred596vnmpr, f0) == 0 && offsetof(gm_tgred596vnmpr, f1) == 8, "layout of `ExprKind`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_taiafe1jasg4m v0; gm_t4d1qrgh0vnq1 v1; void * v2; gm_tgtub0v94d5u5 v3; void * v4; gm_t43d6nbdfap6p v5; gm_te9h6095edflt v6; gm_t79rbdv4rafe5 v7; } f1; } gm_t47bjljfsjgq0;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t5si4verbkncp v1; } f1; } gm_t5asan7c3lidi;
_Static_assert(sizeof(gm_t5si4verbkncp) == 96 && _Alignof(gm_t5si4verbkncp) == 8 && offsetof(gm_t5si4verbkncp, f0) == 0 && offsetof(gm_t5si4verbkncp, f1) == 8 && offsetof(gm_t5si4verbkncp, f2) == 80, "layout of `Expr`");
typedef struct { gm_t1s75i08qtptd f0; gm_t5si4verbkncp f1; uint8_t f2; uint8_t pe[7]; } gm_t73fjcitlc1g0;
_Static_assert(sizeof(gm_tdr614s65srq8) == 72 && _Alignof(gm_tdr614s65srq8) == 8 && offsetof(gm_tdr614s65srq8, f0) == 0 && offsetof(gm_tdr614s65srq8, f1) == 8, "layout of `Abort!Pattern`");
_Static_assert(sizeof(gm_te9h6095edflt) == 80 && _Alignof(gm_te9h6095edflt) == 8 && offsetof(gm_te9h6095edflt, f0) == 0 && offsetof(gm_te9h6095edflt, f1) == 64 && offsetof(gm_te9h6095edflt, f2) == 72, "layout of `(pat: Pattern, value: ^Expr, fallback: ^Expr)`");
typedef struct { gm_t5si4verbkncp f0; uint8_t f1; uint8_t pe[7]; } gm_ti19qe78ki36r;
typedef struct { gm_t08olq97rscn3 f0; gm_t5si4verbkncp f1; } gm_tjtk8h3nu7tan;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t5si4verbkncp v0; gm_tao63pk3r18v5 v1; } f1; } gm_tsfisufd8i8sc;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tsfisufd8i8sc v1; } f1; } gm_t121svsiagdbj;
_Static_assert(sizeof(gm_t47bjljfsjgq0) == 120 && _Alignof(gm_t47bjljfsjgq0) == 8 && offsetof(gm_t47bjljfsjgq0, f0) == 0 && offsetof(gm_t47bjljfsjgq0, f1) == 8, "layout of `StmtKind`");
_Static_assert(sizeof(gm_t5asan7c3lidi) == 104 && _Alignof(gm_t5asan7c3lidi) == 8 && offsetof(gm_t5asan7c3lidi, f0) == 0 && offsetof(gm_t5asan7c3lidi, f1) == 8, "layout of `Abort!Expr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t47bjljfsjgq0 v1; } f1; } gm_t6p5e2p1773co;
_Static_assert(sizeof(gm_t73fjcitlc1g0) == 144 && _Alignof(gm_t73fjcitlc1g0) == 8 && offsetof(gm_t73fjcitlc1g0, f0) == 0 && offsetof(gm_t73fjcitlc1g0, f1) == 40 && offsetof(gm_t73fjcitlc1g0, f2) == 136, "layout of `TupleElem`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t5si4verbkncp v0; gm_tjtk8h3nu7tan v1; gm_t5si4verbkncp v2; } f1; } gm_t7gks08e82ne4;
_Static_assert(sizeof(gm_ti19qe78ki36r) == 104 && _Alignof(gm_ti19qe78ki36r) == 8 && offsetof(gm_ti19qe78ki36r, f0) == 0 && offsetof(gm_ti19qe78ki36r, f1) == 96, "layout of `?Expr`");
_Static_assert(sizeof(gm_tjtk8h3nu7tan) == 128 && _Alignof(gm_tjtk8h3nu7tan) == 8 && offsetof(gm_tjtk8h3nu7tan, f0) == 0 && offsetof(gm_tjtk8h3nu7tan, f1) == 32, "layout of `(name: Ident, value: Expr)`");
_Static_assert(sizeof(gm_tsfisufd8i8sc) == 104 && _Alignof(gm_tsfisufd8i8sc) == 8 && offsetof(gm_tsfisufd8i8sc, f0) == 0 && offsetof(gm_tsfisufd8i8sc, f1) == 8, "layout of `Subscript`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_t47bjljfsjgq0 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tvci7avqdv94q;
_Static_assert(sizeof(gm_t121svsiagdbj) == 112 && _Alignof(gm_t121svsiagdbj) == 8 && offsetof(gm_t121svsiagdbj, f0) == 0 && offsetof(gm_t121svsiagdbj, f1) == 8, "layout of `Abort!Subscript`");
_Static_assert(sizeof(gm_t6p5e2p1773co) == 128 && _Alignof(gm_t6p5e2p1773co) == 8 && offsetof(gm_t6p5e2p1773co, f0) == 0 && offsetof(gm_t6p5e2p1773co, f1) == 8, "layout of `Abort!StmtKind`");
_Static_assert(sizeof(gm_t7gks08e82ne4) == 136 && _Alignof(gm_t7gks08e82ne4) == 8 && offsetof(gm_t7gks08e82ne4, f0) == 0 && offsetof(gm_t7gks08e82ne4, f1) == 8, "layout of `ArgKind`");
typedef struct { gm_t7gks08e82ne4 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tghiimnea794m;
_Static_assert(sizeof(gm_tvci7avqdv94q) == 144 && _Alignof(gm_tvci7avqdv94q) == 8 && offsetof(gm_tvci7avqdv94q, f0) == 0 && offsetof(gm_tvci7avqdv94q, f1) == 8 && offsetof(gm_tvci7avqdv94q, f2) == 128, "layout of `Stmt`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tghiimnea794m v1; } f1; } gm_t9lpn291mmb20;
_Static_assert(sizeof(gm_tghiimnea794m) == 152 && _Alignof(gm_tghiimnea794m) == 8 && offsetof(gm_tghiimnea794m, f0) == 0 && offsetof(gm_tghiimnea794m, f1) == 136, "layout of `Arg`");
_Static_assert(sizeof(gm_t9lpn291mmb20) == 160 && _Alignof(gm_t9lpn291mmb20) == 8 && offsetof(gm_t9lpn291mmb20, f0) == 0 && offsetof(gm_t9lpn291mmb20, f1) == 8, "layout of `Abort!Arg`");
struct gm_fr_add_fix_edits_em0b48a {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* l */
    gm_b0_1 ret;
};
struct gm_fr_add_from_7os0rvi {
    gm_frame h;
    gm_t5si4verbkncp l1; /* first */
    gm_t5si4verbkncp l2; /* lhs */
    gm_t5si4verbkncp l4; /* rhs */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_add_op_99op354 {
    gm_frame h;
    gm_tt7vn9ehj0acr ret;
};
struct gm_fr_at_54906rm {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_at_kw_p0r3sr9 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_at_word_18dnh5f {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_binary_41fr5r5 {
    gm_frame h;
    gm_t5si4verbkncp l2; /* lhs */
    gm_t5si4verbkncp l3; /* rhs */
    gm_t5si4verbkncp ret;
};
struct gm_fr_binary_follows_jeb42bi {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_bit_from_pu2bq19 {
    gm_frame h;
    gm_t5si4verbkncp l1; /* first */
    gm_t5si4verbkncp l2; /* lhs */
    gm_tm4pc0emhrv1g l5; /* t */
    gm_t4gut2c9fj1kt l11; /* d */
    gm_t5si4verbkncp l12; /* rhs */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_bit_op_p81j9u3 {
    gm_frame h;
    gm_tt7vn9ehj0acr ret;
};
struct gm_fr_box_j4urmed {
    gm_frame h;
    gm_t5si4verbkncp l0; /* e */
    void * ret;
};
struct gm_fr_bump_q2i40re {
    gm_frame h;
    gm_tm4pc0emhrv1g l1; /* t */
    gm_tm4pc0emhrv1g ret;
};
struct gm_fr_can_begin_expr_rmia9bs {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_can_begin_type_a3rjrm7 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_case_block_ahead_aoragsv {
    gm_frame h;
    gm_tjhb0nuou5gid l1; /* snap */
    uint8_t ret;
};
struct gm_fr_cmp_op_9gj7im4 {
    gm_frame h;
    gm_tt7vn9ehj0acr ret;
};
struct gm_fr_declaration_at_fkr3fjr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_deny_in_head_06d9o22 {
    gm_frame h;
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_eat_label_7eokqmm {
    gm_frame h;
    gm_t1s75i08qtptd ret;
};
struct gm_fr_eat_qmock9g {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_empty_slice_3v2gjd4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8ckfo47 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dgpnm3t {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fa4sjvq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s801pu6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vj3ckdj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_ends_expr_after_name_5t7p9lg {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_error_expr_dhdi86k {
    gm_frame h;
    gm_t5si4verbkncp ret;
};
struct gm_fr_expected_5famfb9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_1eek7pr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fail_e5kqpus {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_kt31cil {
    gm_frame h;
    gm_t5asan7c3lidi ret;
};
struct gm_fr_format_3nkc0o4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_5k9iv40 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_5nk8afu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_681ria4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_77urtpo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_97n5glo {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_dsta2ql {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_gqrkfjb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_o5o20fv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pb6f6q3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_rr0bp0v {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_generic_type_function_r93le2n {
    gm_frame h;
    void * ret;
};
struct gm_fr_is_arith_l6b4tpf {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_empty_q2f0b93 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_relational_n3goics {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_kind_k239kpg {
    gm_frame h;
    gm_t3fcbuehh3bs2 ret;
};
struct gm_fr_leave_rb20u32 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_list_58nr42v {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_6oos54v {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_fvvkq82 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_ir0h3tc {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_jekodor {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_lo_fp82gt4 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_mk_expr_53qj7nd {
    gm_frame h;
    gm_tgred596vnmpr l1; /* k */
    gm_t5si4verbkncp ret;
};
struct gm_fr_mul_from_mlskgvm {
    gm_frame h;
    gm_t5si4verbkncp l1; /* first */
    gm_t5si4verbkncp l2; /* lhs */
    gm_t5si4verbkncp l4; /* rhs */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_mul_op_ab6loj8 {
    gm_frame h;
    gm_tt7vn9ehj0acr ret;
};
struct gm_fr_next_id_a7upaf4 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_nth_c0r2nvs {
    gm_frame h;
    gm_t3fcbuehh3bs2 ret;
};
struct gm_fr_nth_is_3fgqmcb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_op_text_3o86dat {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_parens_0pje0fd {
    gm_frame h;
    gm_t0vh9i8m50f41 ret;
};
struct gm_fr_parse_add_dh9nvbt {
    gm_frame h;
    gm_t5si4verbkncp l1; /* first */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_arg_t6fq0nq {
    gm_frame h;
    gm_t5si4verbkncp l2; /* e */
    gm_t5si4verbkncp l4; /* e */
    gm_t5si4verbkncp l5; /* e */
    gm_t9lpn291mmb20 ret;
};
struct gm_fr_parse_arms_24fl9da {
    gm_frame h;
    void * l0; /* p */
    gm_trqfvmjtt4sij l1; /* arms */
    gm_b16_8 ret;
};
struct gm_fr_parse_bang_irmkots {
    gm_frame h;
    void * l0; /* p */
    gm_t5si4verbkncp l1; /* lhs */
    gm_ti19qe78ki36r l3; /* rhs */
    gm_t5si4verbkncp l4; /* r */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_bit_h83vs72 {
    gm_frame h;
    gm_t5si4verbkncp l1; /* first */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_block_expr_0j6b78q {
    gm_frame h;
    gm_t79rbdv4rafe5 l1; /* block */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_break_hehputf {
    gm_frame h;
    gm_t1s75i08qtptd l2; /* label */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_call_args_32e205h {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* args */
    gm_thk954m1ol1ig ret;
};
struct gm_fr_parse_case_block_qu5q0eo {
    gm_frame h;
    gm_t5si4verbkncp l1; /* lhs */
    gm_t5si4verbkncp l8; /* m */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_cmp_q5clpig {
    gm_frame h;
    gm_t5si4verbkncp l2; /* first */
    gm_t5si4verbkncp l3; /* lhs */
    gm_t5si4verbkncp l6; /* rhs */
    gm_t5si4verbkncp l7; /* e */
    gm_t4gut2c9fj1kt l9; /* d */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_continue_ertnf67 {
    gm_frame h;
    gm_t1s75i08qtptd l2; /* label */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_dot_suffix_1fk204i {
    gm_frame h;
    gm_t5si4verbkncp l1; /* base */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_expr_bkb2n6e {
    gm_frame h;
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_head_expr_6sofdhn {
    gm_frame h;
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_import_s1hv231 {
    gm_frame h;
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_intrinsic_4ou54h3 {
    gm_frame h;
    gm_tm4pc0emhrv1g l1; /* t */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_logic_ajejref {
    gm_frame h;
    gm_t5si4verbkncp l2; /* lhs */
    gm_ta8ukqal7r82a l5; /* try_x */
    gm_t5si4verbkncp l8; /* body */
    gm_t5si4verbkncp l10; /* rhs */
    gm_t5si4verbkncp l11; /* rhs */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_mul_35e1t49 {
    gm_frame h;
    gm_t5si4verbkncp l1; /* first */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_not_a8b3gjf {
    gm_frame h;
    gm_t5si4verbkncp l2; /* operand */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_operand_o8cn39s {
    gm_frame h;
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_paren_sq1guoi {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* elems */
    gm_t5si4verbkncp l8; /* value */
    gm_t1s75i08qtptd l9; /* name */
    gm_t5si4verbkncp l11; /* value */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_postfix_ao4kstr {
    gm_frame h;
    gm_t5si4verbkncp l3; /* base */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_postfix_ops_2p1csn3 {
    gm_frame h;
    gm_t5si4verbkncp l1; /* base */
    gm_t5si4verbkncp l3; /* e */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_prefix_671fi6d {
    gm_frame h;
    gm_t5si4verbkncp l3; /* operand */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_primary_1vvr4ji {
    gm_frame h;
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_range_o9o2al7 {
    gm_frame h;
    gm_t5si4verbkncp l1; /* first */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_resume_u919e4d {
    gm_frame h;
    gm_t5si4verbkncp l3; /* k */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_return_fjkmc1q {
    gm_frame h;
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_shift_jium2c6 {
    gm_frame h;
    gm_t5si4verbkncp l1; /* first */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_subscript_1hujuhl {
    gm_frame h;
    gm_t5si4verbkncp l1; /* base */
    gm_tsfisufd8i8sc l3; /* s */
    gm_t5si4verbkncp l5; /* index */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_subscript_inner_dhgpovb {
    gm_frame h;
    gm_t5si4verbkncp l6; /* first */
    gm_t121svsiagdbj ret;
};
struct gm_fr_prefix_op_japctlh {
    gm_frame h;
    gm_taari1s0m51a7 ret;
};
struct gm_fr_push_0o3323p {
    gm_frame h;
    gm_tl7hpf5nlilqq l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_d6c76ud {
    gm_frame h;
    gm_tvci7avqdv94q l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_jis5lhu {
    gm_frame h;
    gm_tghiimnea794m l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_l8mrumu {
    gm_frame h;
    gm_t73fjcitlc1g0 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_range_from_5v6ko9m {
    gm_frame h;
    gm_t5si4verbkncp l1; /* first */
    gm_t5si4verbkncp l2; /* lhs */
    gm_t5si4verbkncp l5; /* rhs */
    gm_t5si4verbkncp l6; /* e */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_regrow_08uc6h5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_47d6kh3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_58vn30g {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h08har5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_urfcki5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_ambiguous_try_9uehp8h {
    gm_frame h;
    gm_ta8ukqal7r82a l1; /* a */
    gm_tfsuoomh8f1m3 l3; /* t */
    gm_t4gut2c9fj1kt l5; /* d */
    gm_t0vh9i8m50f41 l6; /* <temporary array> */
    gm_t0vh9i8m50f41 l7; /* <temporary array> */
    gm_b0_1 ret;
};
struct gm_fr_report_diag_big1nsf {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* d */
    gm_b0_1 ret;
};
struct gm_fr_report_djvi2hf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_restore_12su1qd {
    gm_frame h;
    gm_tjhb0nuou5gid l1; /* s */
    gm_b0_1 ret;
};
struct gm_fr_set_restr_p85qqmv {
    gm_frame h;
    gm_toh0ootodhjue ret;
};
struct gm_fr_shift_from_3cnaq25 {
    gm_frame h;
    gm_t5si4verbkncp l1; /* first */
    gm_t5si4verbkncp l2; /* lhs */
    gm_t5si4verbkncp l4; /* rhs */
    gm_t5si4verbkncp l5; /* e */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_shift_op_sro3o9l {
    gm_frame h;
    gm_tt7vn9ehj0acr ret;
};
struct gm_fr_shrink_to_lo_iok07dh {
    gm_frame h;
    gm_tl874t2atnlh3 ret;
};
struct gm_fr_span_bm4ll8d {
    gm_frame h;
    gm_tl874t2atnlh3 ret;
};
struct gm_fr_span_from_1sqap0o {
    gm_frame h;
    gm_tl874t2atnlh3 ret;
};
struct gm_fr_suppress_sdgq6qj {
    gm_frame h;
    gm_b0_1 ret;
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
struct gm_fr_tok_ai6sc12 {
    gm_frame h;
    void * ret;
};
struct gm_fr_truncate_vir0vu7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_unsuppress_722t1fb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_while_expr_9jutp78 {
    gm_frame h;
    gm_t1s75i08qtptd l1; /* label */
    gm_t47bjljfsjgq0 l4; /* k */
    gm_trqfvmjtt4sij l6; /* stmts */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_with_type_params_dmc83ba {
    gm_frame h;
    void * ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq2ceic3f8rp(const uint8_t *a, const uint8_t *b);
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbdg26q4aml(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbihgc69jv3(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbqb4gb1d92(const uint8_t *a, const uint8_t *b);
inline bool gm_eqcdhc1ipuua(const uint8_t *a, const uint8_t *b);
inline bool gm_eqebiqthsuot(const uint8_t *a, const uint8_t *b);
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b);
inline bool gm_eqk7n1cdvnss(const uint8_t *a, const uint8_t *b);
inline bool gm_eqpa2btif7eh(const uint8_t *a, const uint8_t *b);
inline bool gm_eqrv7v3j3o54(const uint8_t *a, const uint8_t *b);
inline bool gm_eqt7ftn1841u(const uint8_t *a, const uint8_t *b);
inline bool gm_eqv3tj1pu43g(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_edits_em0b48a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_add_from_7os0rvi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_tt7vn9ehj0acr gm_f_add_op_99op354(const void * a0);
__attribute__((aligned(4))) gm_tt7vn9ehj0acr gm_f_add_op_99op354_c(gm_t3fcbuehh3bs2 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_at_54906rm(void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) uint8_t gm_f_at_kw_p0r3sr9(void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) uint8_t gm_f_at_reported_kw_name_it872te(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_at_word_18dnh5f(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_binary_41fr5r5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, const void * a2, const void * a3);
__attribute__((aligned(4))) uint8_t gm_f_binary_follows_jeb42bi(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_binary_follows_jeb42bi_c(gm_t3fcbuehh3bs2 a0);
__attribute__((aligned(4))) void gm_f_bit_from_pu2bq19(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_tt7vn9ehj0acr gm_f_bit_op_p81j9u3(const void * a0);
__attribute__((aligned(4))) gm_tt7vn9ehj0acr gm_f_bit_op_p81j9u3_c(gm_t3fcbuehh3bs2 a0);
inline __attribute__((aligned(4))) void * gm_f_box_j4urmed(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_bump_q2i40re(void *gm_out, void * a0);
__attribute__((aligned(4))) void gm_f_bump_reported_kw_name_gs5eq1i(void *gm_out, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_can_begin_expr_rmia9bs(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_can_begin_expr_rmia9bs_c(gm_t3fcbuehh3bs2 a0);
__attribute__((aligned(4))) uint8_t gm_f_can_begin_type_a3rjrm7(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_can_begin_type_a3rjrm7_c(gm_t3fcbuehh3bs2 a0);
__attribute__((aligned(4))) uint8_t gm_f_case_block_ahead_aoragsv(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_optional_error_84lvj6v(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_tt7vn9ehj0acr gm_f_cmp_op_9gj7im4(const void * a0);
__attribute__((aligned(4))) gm_tt7vn9ehj0acr gm_f_cmp_op_9gj7im4_c(gm_t3fcbuehh3bs2 a0);
__attribute__((aligned(4))) uint8_t gm_f_declaration_at_fkr3fjr(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_deny_in_head_06d9o22(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_describe_rhl0asi(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_eat_label_7eokqmm(void *gm_out, void * a0);
__attribute__((aligned(4))) gm_t1s75i08qtptd gm_f_eat_label_7eokqmm_c(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_eat_qmock9g(void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3v2gjd4(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8ckfo47(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dgpnm3t(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fa4sjvq(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s801pu6(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj(void);
__attribute__((aligned(4))) uint8_t gm_f_ends_expr_after_name_5t7p9lg(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_ends_expr_after_name_5t7p9lg_c(gm_t3fcbuehh3bs2 a0);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_enter_5bf793b(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_error_expr_dhdi86k(void *gm_out, void * a0, gm_cseahvg8v7p0vs a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_t0u0j6voh3loe gm_f_expect_ijgfrs1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_expected_5famfb9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_1eek7pr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fail_diag_u0q4kp3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fail_e5kqpus(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_fn_kt31cil(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_fn_pehop12(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3nkc0o4(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5k9iv40(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5nk8afu(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_681ria4(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_77urtpo(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97n5glo(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dsta2ql(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gqrkfjb(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o5o20fv(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pb6f6q3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rr0bp0v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) void * gm_f_generic_type_function_r93le2n(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_arith_l6b4tpf(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_empty_q2f0b93(gm_cseahvg8v7p0vs a0);
__attribute__((aligned(4))) uint8_t gm_f_is_relational_n3goics(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_relational_n3goics_c(gm_t3fcbuehh3bs2 a0);
__attribute__((aligned(4))) void gm_f_keyword_as_name_ipm23p9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_keyword_text_149oqn4(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) void gm_f_kind_k239kpg(void *gm_out, void * a0);
inline __attribute__((aligned(4))) void gm_f_leave_rb20u32(void * a0);
inline __attribute__((aligned(4))) void gm_f_list_58nr42v(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_6oos54v(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_fvvkq82(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jekodor(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) uint32_t gm_f_lo_fp82gt4(void * a0);
__attribute__((aligned(4))) void gm_f_mag_to_u128_f843dal(void *gm_out, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_members_oq7gs8i(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_closure a2);
inline __attribute__((aligned(4))) void gm_f_mk_expr_53qj7nd(void *gm_out, void * a0, const void * a1, gm_cseahvg8v7p0vs a2);
__attribute__((aligned(4))) void gm_f_mul_from_mlskgvm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_tt7vn9ehj0acr gm_f_mul_op_ab6loj8(const void * a0);
__attribute__((aligned(4))) gm_tt7vn9ehj0acr gm_f_mul_op_ab6loj8_c(gm_t3fcbuehh3bs2 a0);
__attribute__((aligned(4))) void * gm_f_new_hq21sop(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_jpqes5m(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_lrokjci(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_next_id_a7upaf4(void * a0);
inline __attribute__((aligned(4))) void gm_f_nth_c0r2nvs(void *gm_out, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_nth_is_3fgqmcb(void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) uint8_t gm_f_nth_is_name_oqhoobd(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_op_text_3o86dat(const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_op_text_3o86dat_c(gm_t3fcbuehh3bs2 a0);
__attribute__((aligned(4))) void gm_f_parens_0pje0fd(void *gm_out, uint32_t a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_t0vh9i8m50f41 gm_f_parens_0pje0fd_c(uint32_t a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) void gm_f_parse_add_dh9nvbt(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_arg_t6fq0nq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_arms_24fl9da(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_attributed_00u9rjp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) void gm_f_parse_bang_irmkots(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_parse_bit_h83vs72(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_block_expr_0j6b78q(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_block_tpg3f1i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_body_ceee9qv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_break_hehputf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_call_args_32e205h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_case_block_qu5q0eo(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_ts6oqppjh0ba3 a2);
__attribute__((aligned(4))) void gm_f_parse_cmp_q5clpig(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_cont_type_ljmco4q(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_continue_ertnf67(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_dot_suffix_1fk204i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_parse_effect_lit_cqei081(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_enum_lit_mkbb9c6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_expr_bkb2n6e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_fn_expr_c9357a4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_for_q8vk3da(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_parse_foreign_l4091na(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_handler_lit_1nkojsu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_head_expr_6sofdhn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_ident_n2c6b75(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_parse_if_shktfou(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_import_s1hv231(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_intrinsic_4ou54h3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_logic_ajejref(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_match_1lcgsrh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_parse_mul_35e1t49(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_name_figjvbe(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_parse_not_a8b3gjf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_parse_operand_o8cn39s(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_paren_sq1guoi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) void gm_f_parse_pattern_mggn9o4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_postfix_ao4kstr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_parse_postfix_ops_2p1csn3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2);
__attribute__((aligned(4))) void gm_f_parse_prefix_671fi6d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_primary_1vvr4ji(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_range_o9o2al7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_resume_u919e4d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_return_fjkmc1q(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_seq_expr_6up60aa(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_shift_jium2c6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_struct_lit_86pp62c(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_subscript_1hujuhl(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_parse_subscript_inner_dhgpovb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_type_2m93dtq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_type_prefix_kfrfcdd(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) void gm_f_parse_untagged_union_6vrru2r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_while_gvp1mcm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_parse_with_hlmj8pt(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_prefix_op_japctlh(const void * a0);
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_prefix_op_japctlh_c(gm_t3fcbuehh3bs2 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_punct_text_ov4r40u(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_jis5lhu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l8mrumu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_range_from_5v6ko9m(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_08uc6h5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_47d6kh3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_report_ambiguous_try_9uehp8h(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_diag_big1nsf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_djvi2hf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_restore_12su1qd(void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_cs3cuou245tr5f gm_f_set_restr_p85qqmv(void * a0, gm_cs3cuou245tr5f a1);
__attribute__((aligned(4))) void gm_f_shift_from_3cnaq25(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_tt7vn9ehj0acr gm_f_shift_op_sro3o9l(const void * a0);
__attribute__((aligned(4))) gm_tt7vn9ehj0acr gm_f_shift_op_sro3o9l_c(gm_t3fcbuehh3bs2 a0);
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_shrink_to_lo_iok07dh(gm_cseahvg8v7p0vs a0);
__attribute__((aligned(4))) void gm_f_snapshot_g4eb69q(void *gm_out, void * a0);
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_bm4ll8d(void * a0);
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_from_1sqap0o(void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_speculate_djd8kc6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1);
__attribute__((aligned(4))) uint8_t gm_f_starts_block_like_8e0988t(void * a0);
inline __attribute__((aligned(4))) void gm_f_suppress_sdgq6qj(void * a0);
__attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_to_c2nvemb(gm_cseahvg8v7p0vs a0, gm_cseahvg8v7p0vs a1);
inline __attribute__((aligned(4))) void gm_f_to_u128_haka99r(void *gm_out, const void * a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_m01t1da(const void * a0);
inline __attribute__((aligned(4))) void * gm_f_tok_ai6sc12(void * a0);
inline __attribute__((aligned(4))) void gm_f_truncate_vir0vu7(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_unsuppress_722t1fb(void * a0);
__attribute__((aligned(4))) void gm_f_while_expr_9jutp78(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_with_type_params_dmc83ba(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
extern uint8_t gm_k3dk9trh827[40] __attribute__((aligned(8)));
extern uint8_t gm_k50bm3gjhs8[40] __attribute__((aligned(8)));
extern uint8_t gm_kg2jo8oslf8[40] __attribute__((aligned(8)));
extern uint8_t gm_ko78ppb6kp1[40] __attribute__((aligned(8)));
extern const uint8_t gm_s1757p1g7h4me[42];
extern const uint8_t gm_s1asl1e1tvb0k[2];
extern const uint8_t gm_s1cqejvllajb6[3];
extern const uint8_t gm_s1llcn0p4qesk[20];
extern const uint8_t gm_s1pandl18hjn0[61];
extern const uint8_t gm_s1pvh8pfrs3ir[7];
extern const uint8_t gm_s1q0n6t6d7g6n[34];
extern const uint8_t gm_s2737i1iq57nf[5];
extern const uint8_t gm_s27pt4vcvtscl[24];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s3tpa8q2q7llg[17];
extern const uint8_t gm_s42atdm90l4do[14];
extern const uint8_t gm_s42b9o00en8pl[34];
extern const uint8_t gm_s4niue72anpss[37];
extern const uint8_t gm_s4puodol85qqo[55];
extern const uint8_t gm_s541gi95epov5[25];
extern const uint8_t gm_s5lrfo6g7933d[50];
extern const uint8_t gm_s5us2hgd173vu[27];
extern const uint8_t gm_s8m5q4i8uoe5j[6];
extern const uint8_t gm_s8n858pjjep3e[10];
extern const uint8_t gm_s8sl52ot187i2[50];
extern const uint8_t gm_s8vhc5kn5i8tv[38];
extern const uint8_t gm_s920dpvvv6cej[4];
extern const uint8_t gm_s9r64t1166q1f[5];
extern const uint8_t gm_sa3k87epai61e[25];
extern const uint8_t gm_sam3pd3469drv[55];
extern const uint8_t gm_saojtqmfeak72[8];
extern const uint8_t gm_sb2k9e71jsraf[7];
extern const uint8_t gm_sb455a3lakuom[60];
extern const uint8_t gm_sbckhsd8r0nr0[20];
extern const uint8_t gm_scvbgrionqh1g[75];
extern const uint8_t gm_sh0is7j09prt2[23];
extern const uint8_t gm_shbaullahutpe[37];
extern const uint8_t gm_sic5vsema0r36[8];
extern const uint8_t gm_sjrimf03ml0ct[13];
extern const uint8_t gm_skefd3dps40es[40];
extern const uint8_t gm_skprsag8qovlp[22];
extern const uint8_t gm_sl7a8f8pe8le9[21];
extern const uint8_t gm_slp04vsc9cddi[49];
extern const uint8_t gm_smglbbtmdmip2[6];
extern const uint8_t gm_smooaouqmm8dj[2];
extern const uint8_t gm_snemlnnsbdb13[46];
extern const uint8_t gm_sngjtfmf0m9iv[21];
extern const uint8_t gm_snoai0j6d9u36[7];
extern const uint8_t gm_so7em1q8clnib[8];
extern const uint8_t gm_sp37n01cv12uv[31];
extern const uint8_t gm_spi47lg4tr80j[3];
extern const uint8_t gm_sqm6u7rqmi1il[19];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src0dtioet3p4f6[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcgfglnv8p059r[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcuiab49hlgv7g[];
extern const uint8_t gm_srde9g7jkr6t8[19];
extern const uint8_t gm_srfagufvviad7[6];
extern const uint8_t gm_sruepcqtlt6q4[15];
extern const uint8_t gm_ss17pl6c176vq[21];
extern const uint8_t gm_ss2l6r6gldk9s[23];
extern const uint8_t gm_ssd99k9slj99i[3];
extern const uint8_t gm_ssf8mqtfpipac[45];
extern const uint8_t gm_st2dnokm1h0jd[5];
extern const uint8_t gm_sujvknhnh5am8[19];
extern const uint8_t gm_sv0fbf330lmcd[8];
extern const uint8_t gm_svhvj3h6g939d[66];
extern const uint8_t gm_svvbeos735pa5[84];
extern const gm_tmpl gm_tpl3ssq6hkk3qrj;
extern const gm_tmpl gm_tpl7jcipkfrf2s5;
extern const gm_tmpl gm_tpla843kfhqtvit;
extern const gm_tmpl gm_tplfqr816g9de0k;
extern const gm_tmpl gm_tplft0ecs37svcn;
extern const gm_tmpl gm_tplg2qlrjk1sunc;
extern const gm_tmpl gm_tpljtd2ora02kne;
extern const gm_tmpl gm_tplk3nkr2eh6don;
extern const gm_tmpl gm_tplotost4gd8bha;
extern const gm_tmpl gm_tplp6jg18c6b0t9;
extern const gm_tmpl gm_tplpqhpj0im1h7j;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq2ceic3f8rp(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b) {
    return (a[0] != 0) == (b[0] != 0);
}
inline bool gm_eqbdg26q4aml(const uint8_t *a, const uint8_t *b) {
    if (!gm_eqbihgc69jv3(a + 0, b + 0)) return false;
    if (!gm_eqk7n1cdvnss(a + 16, b + 16)) return false;
    return true;
}
inline bool gm_eqbihgc69jv3(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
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
inline bool gm_eqcdhc1ipuua(const uint8_t *a, const uint8_t *b) {
    if (a[2] != b[2]) return false;
    return !a[2] || gm_eqbqb4gb1d92(a, b);
}
inline bool gm_eqebiqthsuot(const uint8_t *a, const uint8_t *b) {
    if (a[1] != b[1]) return false;
    return !a[1] || gm_eq929lennfd3(a, b);
}
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqk7n1cdvnss(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqpa2btif7eh(const uint8_t *a, const uint8_t *b) {
    return GM_LD(void *, a) == GM_LD(void *, b);
}
inline bool gm_eqrv7v3j3o54(const uint8_t *a, const uint8_t *b) {
    return GM_LD(void *, a) == GM_LD(void *, b);
}
inline bool gm_eqt7ftn1841u(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)0) return gm_eq0iqiubfm7e(a + 8, b + 8);
    if (ta == (uint8_t)2) return gm_eq2ceic3f8rp(a + 8, b + 8);
    if (ta == (uint8_t)3) return gm_eqrv7v3j3o54(a + 8, b + 8);
    if (ta == (uint8_t)4) return gm_eqpa2btif7eh(a + 8, b + 8);
    if (ta == (uint8_t)5) return gm_eqbdg26q4aml(a + 8, b + 8);
    if (ta == (uint8_t)6) return gm_eq0iqiubfm7e(a + 8, b + 8);
    if (ta == (uint8_t)7) return gm_eq0iqiubfm7e(a + 8, b + 8);
    if (ta == (uint8_t)8) return gm_eqv3tj1pu43g(a + 8, b + 8);
    return true;
}
inline bool gm_eqv3tj1pu43g(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_edits_em0b48a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_add_fix_edits_em0b48a F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* message */
    gm_b16_8 gm_l2; /* edits */
    GM_STACK_CHECK(&F, 232u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_jekodor((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t4 = gm_l2;
    gm_b0_1 t5 = gm_f_extend_1eek7pr((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t6 = gm_l0;
        void * t7 = (void *)(((uint8_t *)t6) + 120);
        gm_b16_8 t8 = gm_l1;
        gm_trqfvmjtt4sij t9 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
        gm_tl7hpf5nlilqq t10;
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 0), t8);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t10 + 16), t9);
        gm_b0_1 t11 = gm_f_push_0o3323p((void *)NULL, cx, NULL, t7, &t10);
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
inline __attribute__((aligned(4))) uint8_t gm_f_at_54906rm(void * a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_at_54906rm F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t3fcbuehh3bs2 t3;
    gm_f_kind_k239kpg((void *)&t3, t2);
    gm_t9qkh0rsooc8d t4 = gm_l1;
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t3) + 0));
    uint8_t t6 = (uint8_t)(t5 == ((uint8_t)8ULL));
    if (t6) {
        gm_t9qkh0rsooc8d t7 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t3) + 8));
        t6 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t7), ((uint8_t *)&t4));
    }
    uint8_t t8 = (uint8_t)(t6);
    gm_t3fcbuehh3bs2 t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&t9 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)8ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t9 + 8), t4);
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_at_kw_p0r3sr9(void * a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_at_kw_p0r3sr9 F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t3fcbuehh3bs2 t3;
    gm_f_kind_k239kpg((void *)&t3, t2);
    gm_t9qkh0rsooc8d t4 = gm_l1;
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t3) + 0));
    uint8_t t6 = (uint8_t)(t5 == ((uint8_t)2ULL));
    if (t6) {
        gm_t9qkh0rsooc8d t7 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t3) + 8));
        t6 = (uint8_t)gm_eq2ceic3f8rp(((uint8_t *)&t7), ((uint8_t *)&t4));
    }
    uint8_t t8 = (uint8_t)(t6);
    gm_t3fcbuehh3bs2 t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&t9 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)2ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t9 + 8), t4);
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_at_word_18dnh5f(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_at_word_18dnh5f F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* word */
    gm_b16_8 gm_l2; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 135u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    gm_t3fcbuehh3bs2 gm_l4;
    void * t5 = gm_l0;
    gm_f_nth_c0r2nvs((void *)&gm_l4, t5, ((uint64_t)0ULL));
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
            gm_l2 = t8;
            gm_b16_8 t9 = gm_l2;
            gm_b16_8 t10 = gm_l1;
            uint8_t t11 = (gm_eq0iqiubfm7e(((uint8_t *)&t9), ((uint8_t *)&t10)));
            gm_l3 = t11;
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcuiab49hlgv7g, 173, 58);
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
inline __attribute__((aligned(4))) void * gm_f_box_j4urmed(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_box_j4urmed F;
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    void * t2 = gm_f_new_ve8bb01((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l0)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k50bm3gjhs8)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t2;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_bump_q2i40re(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bump_q2i40re F;
    void * gm_l0; /* p */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        void * t3 = gm_f_tok_ai6sc12(t2);
        memmove(((uint8_t *)&F.l1), ((uint8_t *)t3), 48);
    }
    {
        uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t5 = (uint8_t)(!(t4 == ((uint8_t)9ULL)));
        gm_t3fcbuehh3bs2 t6 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&F.l1));
        gm_t3fcbuehh3bs2 t7;
        GM_ST(uint8_t, (uint8_t *)&t7 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t7 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t7 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t7 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t7 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t7 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)9ULL));
        if (t5) {
            void * t8 = gm_l0;
            void * t9 = gm_l0;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 72));
            uint64_t r11; bool o12 = __builtin_add_overflow(t10, ((uint64_t)1ULL), &r11);
            if (o12) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 141, 9);
            uint64_t t13 = r11;
            GM_ST(uint64_t, (((uint8_t *)t8) + 72), t13);
            void * t14 = gm_l0;
            uint32_t t15 = GM_LD(uint32_t, ((((uint8_t *)&F.l1) + 32) + 8));
            GM_ST(uint32_t, (((uint8_t *)t14) + 80), t15);
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 48);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_deny_in_head_06d9o22(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_deny_in_head_06d9o22 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* what */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 128));
    if (t3) {
        void * t4 = gm_l0;
        void * t5 = gm_l0;
        gm_tl874t2atnlh3 t6 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t5));
        gm_b16_8 t7 = gm_l1;
        gm_tnpifv20irnph t8;
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t7);
        gm_b16_8 t9 = gm_f_format_3nkc0o4((void *)NULL, cx, NULL, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t4, t6, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9qkh0rsooc8d t12;
        ((uint8_t *)&t12)[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&t12 + 1), GM_ZERO(gm_b0_1));
        F.ret = t12;
        goto gm_fret;
    }
    gm_t9qkh0rsooc8d t13;
    ((uint8_t *)&t13)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t13 + 1), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) uint8_t gm_f_eat_qmock9g(void * a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_eat_qmock9g F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 78u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    uint8_t t4 = gm_f_at_54906rm(t2, t3);
    uint8_t t5 = (uint8_t)!t4;
    if (t5) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    gm_tm4pc0emhrv1g t7;
    gm_f_bump_q2i40re((void *)&t7, t6);
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3v2gjd4(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3v2gjd4 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 48)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8ckfo47(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8ckfo47 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 144)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dgpnm3t(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_dgpnm3t F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fa4sjvq(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fa4sjvq F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 152)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s801pu6(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_s801pu6 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_vj3ckdj F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 144)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_error_expr_dhdi86k(void *gm_out, void * a0, gm_cseahvg8v7p0vs a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_error_expr_dhdi86k F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
    GM_STACK_CHECK_SHALLOW(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_tgred596vnmpr t4;
    memset(&t4, 0, sizeof t4);
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)49ULL));
    gm_f_mk_expr_53qj7nd((void *)&(*(gm_t5si4verbkncp *)gm_out), t2, &t4, GM_CONV(gm_cseahvg8v7p0vs, t3));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_expected_5famfb9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_expected_5famfb9 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* what */
    GM_STACK_CHECK(&F, 188u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l0;
        gm_tl874t2atnlh3 t4 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t3));
        gm_b16_8 t5 = gm_l1;
        void * t6 = gm_l0;
        gm_t3fcbuehh3bs2 t7;
        gm_f_kind_k239kpg((void *)&t7, t6);
        gm_b16_8 t8 = gm_f_describe_rhl0asi((void *)NULL, cx, NULL, &t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t9;
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t5);
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
        gm_b16_8 t10 = gm_f_format_681ria4((void *)NULL, cx, NULL, &t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        gm_b0_1 t12 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t2, t4, t11);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_1eek7pr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_1eek7pr F;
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
    uint64_t r7; bool o8 = __builtin_sub_overflow(t5, t6, &r7);
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 98, 8);
    uint64_t t9 = r7;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t11 = (t9 < t10);
    if (t11) {
        void * t12 = gm_l0;
        uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_b16_8 t14 = gm_l1;
        gm_b0_1 t15 = gm_f_regrow_urfcki5((void *)NULL, cx, NULL, t12, t13, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t16 = gm_l0;
        void * t17 = GM_LD(void *, ((uint8_t *)t16));
        uint64_t t18 = gm_l2;
        uint64_t t19 = gm_l2;
        uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t r21; bool o22 = __builtin_add_overflow(t19, t20, &r21);
        if (o22) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 102, 36);
        uint64_t t23 = r21;
        uint64_t t24 = ((uintptr_t)t23) - (uintptr_t)t18;
        gm_b16_8 t25;
        GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t17 + (uintptr_t)t18 * 32)));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
        gm_b16_8 t26 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t25)), GM_LD(void *, ((uint8_t *)&t26)), GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) * 32);
    }
    void * t27 = gm_l0;
    void * t28 = gm_l0;
    void * t29 = GM_LD(void *, ((uint8_t *)t28));
    uint64_t t30 = gm_l2;
    uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t r32; bool o33 = __builtin_add_overflow(t30, t31, &r32);
    if (o33) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 104, 30);
    uint64_t t34 = r32;
    uint64_t t35 = ((uintptr_t)t34) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t36;
    GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t29 + (uintptr_t)((uint64_t)0ULL) * 32)));
    GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
    GM_ST(gm_b16_8, ((uint8_t *)t27), t36);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fail_e5kqpus(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_fail_e5kqpus F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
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
    gm_b0_1 t6 = gm_f_fail_diag_u0q4kp3((void *)NULL, cx, NULL, t2, &t5);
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
inline __attribute__((aligned(4))) void gm_f_fn_kt31cil(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_kt31cil F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_bang_irmkots *)((&F.h)->up))->l0));
        gm_tm4pc0emhrv1g t3;
        gm_f_bump_q2i40re((void *)&t3, t2);
    }
    {
        void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_bang_irmkots *)((&F.h)->up))->l0));
        gm_f_parse_type_2m93dtq((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3nkc0o4(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_3nkc0o4 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1757p1g7h4me));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(41));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplg2qlrjk1sunc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5k9iv40(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_5k9iv40 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8n858pjjep3e));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpla843kfhqtvit), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5nk8afu(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_5nk8afu F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s42b9o00en8pl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(33));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplft0ecs37svcn), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_681ria4(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_681ria4 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_skprsag8qovlp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(21));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpljtd2ora02kne), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_77urtpo(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_77urtpo F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sngjtfmf0m9iv));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplpqhpj0im1h7j), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97n5glo(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_97n5glo F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_scvbgrionqh1g));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(74));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplp6jg18c6b0t9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dsta2ql(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_dsta2ql F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sb2k9e71jsraf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplfqr816g9de0k), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gqrkfjb(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_gqrkfjb F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_ss2l6r6gldk9s));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(22));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplotost4gd8bha), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o5o20fv(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_o5o20fv F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_svvbeos735pa5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(83));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk3nkr2eh6don), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pb6f6q3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pb6f6q3 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1pandl18hjn0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(60));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl3ssq6hkk3qrj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rr0bp0v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_rr0bp0v F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ss17pl6c176vq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl7jcipkfrf2s5), t3);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_empty_q2f0b93(gm_cseahvg8v7p0vs a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_empty_q2f0b93 F;
    gm_tl874t2atnlh3 gm_l0; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 23u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = GM_CONV(gm_tl874t2atnlh3, a0);
    uint32_t t2 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
    uint32_t t3 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t4 = ((t2 == t3));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_kind_k239kpg(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_k239kpg F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_f_tok_ai6sc12(t2);
    memmove(gm_out, ((uint8_t *)t3), 32);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_leave_rb20u32(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_leave_rb20u32 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 132));
    uint32_t r5; bool o6 = __builtin_sub_overflow(t4, ((uint32_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `-`", gm_srcuiab49hlgv7g, 396, 5);
    uint32_t t7 = r5;
    GM_ST(uint32_t, (((uint8_t *)t2) + 132), t7);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_58nr42v(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_58nr42v F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3v2gjd4();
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
inline __attribute__((aligned(4))) void gm_f_list_6oos54v(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_6oos54v F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fa4sjvq();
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
inline __attribute__((aligned(4))) void gm_f_list_fvvkq82(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fvvkq82 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8ckfo47();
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
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ir0h3tc F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vj3ckdj();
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
inline __attribute__((aligned(4))) void gm_f_list_jekodor(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jekodor F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s801pu6();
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
inline __attribute__((aligned(4))) uint32_t gm_f_lo_fp82gt4(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lo_fp82gt4 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tl874t2atnlh3 gm_l1;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t2));
    gm_l1 = t3;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_mk_expr_53qj7nd(void *gm_out, void * a0, const void * a1, gm_cseahvg8v7p0vs a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mk_expr_53qj7nd F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l2; /* at */
    GM_STACK_CHECK_SHALLOW(&F, 116u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = GM_CONV(gm_tl874t2atnlh3, a2);
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_next_id_a7upaf4(t2);
    gm_tl874t2atnlh3 t4 = gm_l2;
    gm_tgred596vnmpr t5 = GM_LD(gm_tgred596vnmpr, ((uint8_t *)&F.l1));
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 92, 0);
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 0), t3);
    GM_ST(gm_tgred596vnmpr, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 8), t5);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 80), t4);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint32_t gm_f_next_id_a7upaf4(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_next_id_a7upaf4 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* id */
    void * gm_l2; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 100u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 56));
    uint32_t t4 = GM_LD(uint32_t, ((uint8_t *)t3));
    gm_l1 = t4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 56));
    void * t7 = (void *)((uint8_t *)t6);
    gm_l2 = t7;
    void * t8 = gm_l2;
    void * t9 = gm_l2;
    uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)t9));
    uint32_t r11; bool o12 = __builtin_add_overflow(t10, ((uint32_t)1ULL), &r11);
    if (o12) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 405, 5);
    uint32_t t13 = r11;
    GM_ST(uint32_t, ((uint8_t *)t8), t13);
    uint32_t t14 = gm_l1;
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_nth_c0r2nvs(void *gm_out, void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_nth_c0r2nvs F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 8) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 72));
    uint64_t t7 = gm_l1;
    uint64_t r8; bool o9 = __builtin_add_overflow(t6, t7, &r8);
    if (o9) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 130, 70);
    uint64_t t10 = r8;
    void * t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t11) + 8) + 8));
    uint64_t r13; bool o14 = __builtin_sub_overflow(t12, ((uint64_t)1ULL), &r13);
    if (o14) gm_trap("integer overflow in `-`", gm_srcuiab49hlgv7g, 130, 85);
    uint64_t t15 = r13;
    uint64_t t16 = (t10 < t15 ? t10 : t15);
    if ((uintptr_t)t16 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t16, t4, gm_srcuiab49hlgv7g, 130, 62);
    memmove(gm_out, (((uint8_t *)t3) + (uintptr_t)t16 * 48), 32);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint8_t gm_f_nth_is_3fgqmcb(void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_nth_is_3fgqmcb F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* n */
    gm_t9qkh0rsooc8d gm_l2; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    gm_t3fcbuehh3bs2 t4;
    gm_f_nth_c0r2nvs((void *)&t4, t2, t3);
    gm_t9qkh0rsooc8d t5 = gm_l2;
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
    uint8_t t7 = (uint8_t)(t6 == ((uint8_t)8ULL));
    if (t7) {
        gm_t9qkh0rsooc8d t8 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t4) + 8));
        t7 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t8), ((uint8_t *)&t5));
    }
    uint8_t t9 = (uint8_t)(t7);
    gm_t3fcbuehh3bs2 t10;
    GM_ST(uint8_t, (uint8_t *)&t10 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t10 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t10 + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&t10 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t10 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t10 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t10 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t10 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)8ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t10 + 8), t5);
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_arms_24fl9da(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_arms_24fl9da F;
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_58nr42v((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    void * t3 = F.l0;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s8m5q4i8uoe5j));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(5));
    gm_closure t5 = ((gm_closure){(void *)gm_f_fn_pehop12, (void *)&F.h, cx});
    gm_b0_1 t6 = gm_f_members_oq7gs8i((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) void gm_f_parse_mul_35e1t49(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_mul_35e1t49 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 225u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l2;
    {
        void * t2 = gm_l0;
        gm_f_parse_prefix_671fi6d((void *)&gm_l2, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t3) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l1), (((uint8_t *)&gm_l2) + 8), 96);
    }
    {
        void * t4 = gm_l0;
        gm_t5si4verbkncp t5 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l1));
        gm_f_mul_from_mlskgvm((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t4, &t5);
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
inline __attribute__((aligned(4))) void gm_f_parse_operand_o8cn39s(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_operand_o8cn39s F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_f_parse_body_ceee9qv((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t2);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0o3323p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dgpnm3t();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_58vn30g((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 56), ((uint8_t *)a1), 56);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 56)));
    GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
    GM_ST(gm_b16_8, ((uint8_t *)t15), t23);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d6c76ud F;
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
        gm_b16_8 t9 = gm_f_empty_slice_vj3ckdj();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h08har5((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 144), ((uint8_t *)&F.l1), 144);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 144)));
    GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
    GM_ST(gm_b16_8, ((uint8_t *)t15), t23);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_jis5lhu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_jis5lhu F;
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
        gm_b16_8 t9 = gm_f_empty_slice_fa4sjvq();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_08uc6h5((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 152), ((uint8_t *)&F.l1), 152);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 152)));
    GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
    GM_ST(gm_b16_8, ((uint8_t *)t15), t23);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l8mrumu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_l8mrumu F;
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
        gm_b16_8 t9 = gm_f_empty_slice_8ckfo47();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_47d6kh3((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 144), ((uint8_t *)a1), 144);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 144)));
    GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
    GM_ST(gm_b16_8, ((uint8_t *)t15), t23);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_08uc6h5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_08uc6h5 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)152ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_47d6kh3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_47d6kh3 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)144ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_58vn30g F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)56ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h08har5 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)144ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_urfcki5 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_diag_big1nsf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_report_diag_big1nsf F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 136));
    uint64_t r5; bool o6 = __builtin_add_overflow(t4, ((uint64_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 258, 5);
    uint64_t t7 = r5;
    GM_ST(uint64_t, (((uint8_t *)t2) + 136), t7);
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 64));
    gm_b0_1 t10 = gm_f_push_o4ckdr1((void *)NULL, cx, NULL, t9, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_djvi2hf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_report_djvi2hf F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 136));
    uint64_t r5; bool o6 = __builtin_add_overflow(t4, ((uint64_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 252, 5);
    uint64_t t7 = r5;
    GM_ST(uint64_t, (((uint8_t *)t2) + 136), t7);
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 64));
    gm_tl874t2atnlh3 t10 = gm_l1;
    gm_b16_8 t11 = gm_l2;
    gm_b0_1 t12 = gm_f_report_eardf07((void *)NULL, cx, NULL, t9, t10, t11);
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
    gm_b0_1 t6 = gm_f_push_o4ckdr1((void *)NULL, cx, NULL, t2, &t5);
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
inline __attribute__((aligned(4))) void gm_f_restore_12su1qd(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_restore_12su1qd F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 123u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((uint8_t *)a1));
    GM_ST(uint64_t, (((uint8_t *)t2) + 72), t3);
    void * t4 = gm_l0;
    uint32_t t5 = GM_LD(uint32_t, (((uint8_t *)a1) + 8));
    GM_ST(uint32_t, (((uint8_t *)t4) + 80), t5);
    void * t6 = gm_l0;
    gm_tf5srh4mp4b3i t7 = GM_LD(gm_tf5srh4mp4b3i, (((uint8_t *)a1) + 16));
    GM_ST(gm_tf5srh4mp4b3i, (((uint8_t *)t6) + 144), t7);
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)a1) + 32));
    GM_ST(uint64_t, (((uint8_t *)t8) + 136), t9);
    void * t10 = gm_l0;
    uint32_t t11 = GM_LD(uint32_t, (((uint8_t *)a1) + 40));
    GM_ST(uint32_t, (((uint8_t *)t10) + 132), t11);
    void * t12 = gm_l0;
    void * t13 = (void *)(((uint8_t *)t12) + 88);
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)a1) + 48));
    gm_f_truncate_vir0vu7(t13, t14);
    void * t15 = gm_l0;
    gm_toh0ootodhjue t16 = GM_LD(gm_toh0ootodhjue, (((uint8_t *)a1) + 56));
    GM_ST(gm_toh0ootodhjue, (((uint8_t *)t15) + 128), t16);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_cs3cuou245tr5f gm_f_set_restr_p85qqmv(void * a0, gm_cs3cuou245tr5f a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_set_restr_p85qqmv F;
    void * gm_l0; /* p */
    gm_toh0ootodhjue gm_l1; /* r */
    gm_toh0ootodhjue gm_l2; /* old */
    GM_STACK_CHECK_SHALLOW(&F, 45u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_toh0ootodhjue, a1);
    void * t2 = gm_l0;
    gm_toh0ootodhjue t3 = GM_LD(gm_toh0ootodhjue, (((uint8_t *)t2) + 128));
    gm_l2 = t3;
    void * t4 = gm_l0;
    gm_toh0ootodhjue t5 = gm_l1;
    GM_ST(gm_toh0ootodhjue, (((uint8_t *)t4) + 128), t5);
    gm_toh0ootodhjue t6 = gm_l2;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cs3cuou245tr5f, F.ret);
gm_fprop:
    return GM_CONV(gm_cs3cuou245tr5f, F.ret);
}
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_shrink_to_lo_iok07dh(gm_cseahvg8v7p0vs a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_shrink_to_lo_iok07dh F;
    gm_tl874t2atnlh3 gm_l0; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = GM_CONV(gm_tl874t2atnlh3, a0);
    uint32_t t2 = GM_LD(uint32_t, ((uint8_t *)&gm_l0));
    uint32_t t3 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
    gm_tl874t2atnlh3 t5;
    GM_ST(uint32_t, ((uint8_t *)&t5 + 0), t2);
    GM_ST(uint32_t, ((uint8_t *)&t5 + 4), t3);
    GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
gm_fprop:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
}
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_bm4ll8d(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_span_bm4ll8d F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_f_tok_ai6sc12(t2);
    gm_tl874t2atnlh3 t4 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t3) + 32));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
gm_fprop:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
}
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_from_1sqap0o(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_span_from_1sqap0o F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    GM_STACK_CHECK_SHALLOW(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)t2));
    uint32_t t4 = gm_l1;
    void * t5 = gm_l0;
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t5) + 80));
    uint32_t t7 = gm_l1;
    uint32_t t8 = (t6 > t7 ? t6 : t7);
    gm_tl874t2atnlh3 t9;
    GM_ST(uint32_t, ((uint8_t *)&t9 + 0), t3);
    GM_ST(uint32_t, ((uint8_t *)&t9 + 4), t4);
    GM_ST(uint32_t, ((uint8_t *)&t9 + 8), t8);
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
gm_fprop:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
}
inline __attribute__((aligned(4))) void gm_f_suppress_sdgq6qj(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_suppress_sdgq6qj F;
    void * gm_l0; /* ds */
    GM_STACK_CHECK_SHALLOW(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 56));
    uint32_t r5; bool o6 = __builtin_add_overflow(t4, ((uint32_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 156, 5);
    uint32_t t7 = r5;
    GM_ST(uint32_t, (((uint8_t *)t2) + 56), t7);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) void * gm_f_tok_ai6sc12(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_tok_ai6sc12 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 8) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 72));
    void * t7 = gm_l0;
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t7) + 8) + 8));
    uint64_t r9; bool o10 = __builtin_sub_overflow(t8, ((uint64_t)1ULL), &r9);
    if (o10) gm_trap("integer overflow in `-`", gm_srcuiab49hlgv7g, 126, 73);
    uint64_t t11 = r9;
    uint64_t t12 = (t6 < t11 ? t6 : t11);
    if ((uintptr_t)t12 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t12, t4, gm_srcuiab49hlgv7g, 126, 56);
    void * t13 = (void *)(((uint8_t *)t3) + (uintptr_t)t12 * 48);
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_truncate_vir0vu7(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_vir0vu7 F;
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
inline __attribute__((aligned(4))) void gm_f_unsuppress_722t1fb(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_unsuppress_722t1fb F;
    void * gm_l0; /* ds */
    GM_STACK_CHECK_SHALLOW(&F, 45u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, (((uint8_t *)t2) + 56));
    uint8_t t4 = (t3 > ((uint32_t)0ULL));
    if (t4) {
        void * t5 = gm_l0;
        void * t6 = gm_l0;
        uint32_t t7 = GM_LD(uint32_t, (((uint8_t *)t6) + 56));
        uint32_t r8; bool o9 = __builtin_sub_overflow(t7, ((uint32_t)1ULL), &r8);
        if (o9) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 160, 28);
        uint32_t t10 = r8;
        GM_ST(uint32_t, (((uint8_t *)t5) + 56), t10);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_add_from_7os0rvi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_from_7os0rvi F;
    void * gm_l0; /* p */
    gm_ts6oqppjh0ba3 gm_l3; /* op */
    GM_STACK_CHECK(&F, 735u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l5;
    gm_tt7vn9ehj0acr gm_l6;
    gm_t5asan7c3lidi gm_l7;
    {
        void * t5 = gm_l0;
        gm_t5si4verbkncp t6 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)a1));
        gm_f_mul_from_mlskgvm((void *)&gm_l5, (void *)NULL, cx, NULL, t5, &t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t7) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l5) + 8), 96);
    }
    {
        for (;;) {
            void * t8 = gm_l0;
            gm_t3fcbuehh3bs2 t9;
            gm_f_kind_k239kpg((void *)&t9, t8);
            gm_tt7vn9ehj0acr t10 = gm_f_add_op_99op354(&t9);
            gm_l6 = t10;
            uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l6))[2] != 0);
            if (!t11) {
                goto gm_lb1;
            }
            gm_ts6oqppjh0ba3 t12 = GM_LD(gm_ts6oqppjh0ba3, ((uint8_t *)&gm_l6));
            gm_l3 = t12;
            {
                {
                    void * t13 = gm_l0;
                    gm_tm4pc0emhrv1g t14;
                    gm_f_bump_q2i40re((void *)&t14, t13);
                }
                {
                    void * t15 = gm_l0;
                    gm_f_parse_mul_35e1t49((void *)&gm_l7, (void *)NULL, cx, NULL, t15);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t16 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                if (t16) {
                } else {
                    memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                    ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l7) + 8), 96);
                }
                {
                    void * t17 = gm_l0;
                    gm_ts6oqppjh0ba3 t18 = gm_l3;
                    gm_t5si4verbkncp t19 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
                    gm_t5si4verbkncp t20 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l4));
                    gm_f_binary_41fr5r5((void *)&F.l2, (void *)NULL, cx, NULL, t17, t18, &t19, &t20);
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
        gm_t5si4verbkncp t21 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t21);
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
__attribute__((aligned(4))) gm_tt7vn9ehj0acr gm_f_add_op_99op354(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_add_op_99op354 F;
    gm_t3fcbuehh3bs2 gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 127u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tt7vn9ehj0acr gm_l1;
    {
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)8ULL));
            if (!t13) {
                goto gm_lb2;
            }
            uint8_t t14 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)0ULL));
            if (!t15) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t16;
            GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)0ULL));
            gm_ts6oqppjh0ba3 t17;
            GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)0ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t17 + 1), t16);
            gm_tt7vn9ehj0acr t18;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t18), t17);
            ((uint8_t *)&t18)[2] = 1;
            gm_l1 = t18;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)8ULL));
            if (!t20) {
                goto gm_lb3;
            }
            uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)10ULL));
            if (!t22) {
                goto gm_lb3;
            }
            gm_t9qkh0rsooc8d t23;
            GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)1ULL));
            gm_ts6oqppjh0ba3 t24;
            GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)0ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t24 + 1), t23);
            gm_tt7vn9ehj0acr t25;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t25), t24);
            ((uint8_t *)&t25)[2] = 1;
            gm_l1 = t25;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)8ULL));
            if (!t27) {
                goto gm_lb4;
            }
            uint8_t t28 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)14ULL));
            if (!t29) {
                goto gm_lb4;
            }
            gm_t9qkh0rsooc8d t30;
            GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)2ULL));
            gm_ts6oqppjh0ba3 t31;
            GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)0ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t31 + 1), t30);
            gm_tt7vn9ehj0acr t32;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t32), t31);
            ((uint8_t *)&t32)[2] = 1;
            gm_l1 = t32;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)8ULL));
            if (!t34) {
                goto gm_lb5;
            }
            uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t36 = (uint8_t)(t35 == ((uint8_t)18ULL));
            if (!t36) {
                goto gm_lb5;
            }
            gm_t9qkh0rsooc8d t37;
            GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)3ULL));
            gm_ts6oqppjh0ba3 t38;
            GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)0ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t38 + 1), t37);
            gm_tt7vn9ehj0acr t39;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t39), t38);
            ((uint8_t *)&t39)[2] = 1;
            gm_l1 = t39;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)8ULL));
            if (!t41) {
                goto gm_lb6;
            }
            uint8_t t42 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)1ULL));
            if (!t43) {
                goto gm_lb6;
            }
            gm_t9qkh0rsooc8d t44;
            GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)0ULL));
            gm_ts6oqppjh0ba3 t45;
            GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)1ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t45 + 1), t44);
            gm_tt7vn9ehj0acr t46;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t46), t45);
            ((uint8_t *)&t46)[2] = 1;
            gm_l1 = t46;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)8ULL));
            if (!t48) {
                goto gm_lb7;
            }
            uint8_t t49 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t50 = (uint8_t)(t49 == ((uint8_t)11ULL));
            if (!t50) {
                goto gm_lb7;
            }
            gm_t9qkh0rsooc8d t51;
            GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)1ULL));
            gm_ts6oqppjh0ba3 t52;
            GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)1ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 1), t51);
            gm_tt7vn9ehj0acr t53;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t53), t52);
            ((uint8_t *)&t53)[2] = 1;
            gm_l1 = t53;
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t55 = (uint8_t)(t54 == ((uint8_t)8ULL));
            if (!t55) {
                goto gm_lb8;
            }
            uint8_t t56 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)15ULL));
            if (!t57) {
                goto gm_lb8;
            }
            gm_t9qkh0rsooc8d t58;
            GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)2ULL));
            gm_ts6oqppjh0ba3 t59;
            GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)1ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t59 + 1), t58);
            gm_tt7vn9ehj0acr t60;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t60), t59);
            ((uint8_t *)&t60)[2] = 1;
            gm_l1 = t60;
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t62 = (uint8_t)(t61 == ((uint8_t)8ULL));
            if (!t62) {
                goto gm_lb9;
            }
            uint8_t t63 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t64 = (uint8_t)(t63 == ((uint8_t)19ULL));
            if (!t64) {
                goto gm_lb9;
            }
            gm_t9qkh0rsooc8d t65;
            GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)3ULL));
            gm_ts6oqppjh0ba3 t66;
            GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)1ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t66 + 1), t65);
            gm_tt7vn9ehj0acr t67;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t67), t66);
            ((uint8_t *)&t67)[2] = 1;
            gm_l1 = t67;
            goto gm_lb1;
        }
gm_lb9:;
        {
            gm_tt7vn9ehj0acr t68;
            memset(&t68, 0, sizeof t68);
            gm_l1 = t68;
            goto gm_lb1;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 61, 52);
    }
gm_lb1:;
    gm_tt7vn9ehj0acr t69 = gm_l1;
    F.ret = t69;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tt7vn9ehj0acr gm_f_add_op_99op354_c(gm_t3fcbuehh3bs2 a0) { return gm_f_add_op_99op354(&a0); }
inline __attribute__((aligned(4))) void gm_f_binary_41fr5r5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, const void * a2, const void * a3) {
    struct gm_fr_binary_41fr5r5 F;
    void * gm_l0; /* p */
    gm_ts6oqppjh0ba3 gm_l1; /* op */
    GM_STACK_CHECK(&F, 168u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    memcpy(&F.l3, a3, sizeof F.l3);
    void * t2 = gm_l0;
    gm_ts6oqppjh0ba3 t3 = gm_l1;
    void * t4 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l2)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l3)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trl9d7m1k5lbd t6;
    GM_ST(uint16_t, (uint8_t *)&t6 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t6 + 4, 0);
    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t6 + 0), t3);
    GM_ST(void *, ((uint8_t *)&t6 + 8), t4);
    GM_ST(void *, ((uint8_t *)&t6 + 16), t5);
    gm_tl874t2atnlh3 t7 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l2) + 80));
    gm_tl874t2atnlh3 t8 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l3) + 80));
    gm_tgred596vnmpr t9;
    memset(&t9, 0, sizeof t9);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)13ULL));
    GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t9 + 8), t6);
    gm_tl874t2atnlh3 t10 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t7), GM_CONV(gm_cseahvg8v7p0vs, t8)));
    gm_f_mk_expr_53qj7nd((void *)&(*(gm_t5si4verbkncp *)gm_out), t2, &t9, GM_CONV(gm_cseahvg8v7p0vs, t10));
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
__attribute__((aligned(4))) uint8_t gm_f_binary_follows_jeb42bi(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_binary_follows_jeb42bi F;
    gm_t3fcbuehh3bs2 gm_l0; /* k */
    gm_t9qkh0rsooc8d gm_l1; /* kw */
    gm_t9qkh0rsooc8d gm_l2; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l3;
    uint8_t gm_l4;
    {
        {
            uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t47 = (uint8_t)(t46 == ((uint8_t)2ULL));
            if (!t47) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t48 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)a0) + 8));
            gm_l1 = t48;
            gm_t9qkh0rsooc8d t49 = gm_l1;
            gm_t9qkh0rsooc8d t50;
            GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)16ULL));
            gm_t9qkh0rsooc8d t51;
            GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)15ULL));
            gm_t0am46iohlpol t52;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 0), t50);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 1), t51);
            uint8_t t53 = 0;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t52) + 0, ((uint8_t *)&t49))) t53 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t52) + 1, ((uint8_t *)&t49))) t53 = 1;
            uint8_t t54 = (uint8_t)(t53);
            gm_l3 = t54;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t56 = (uint8_t)(t55 == ((uint8_t)8ULL));
            if (!t56) {
                goto gm_lb3;
            }
            gm_t9qkh0rsooc8d t57 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)a0) + 8));
            gm_l2 = t57;
            {
                {
                    {
                        {
                            uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t59 = (uint8_t)(t58 == ((uint8_t)68ULL));
                            if (!t59) {
                                goto gm_lb7;
                            }
                            goto gm_lb6;
                        }
gm_lb7:;
                        {
                            uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t61 = (uint8_t)(t60 == ((uint8_t)69ULL));
                            if (!t61) {
                                goto gm_lb8;
                            }
                            goto gm_lb6;
                        }
gm_lb8:;
                        {
                            uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)41ULL));
                            if (!t63) {
                                goto gm_lb9;
                            }
                            goto gm_lb6;
                        }
gm_lb9:;
                        {
                            uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t65 = (uint8_t)(t64 == ((uint8_t)42ULL));
                            if (!t65) {
                                goto gm_lb10;
                            }
                            goto gm_lb6;
                        }
gm_lb10:;
                        {
                            uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t67 = (uint8_t)(t66 == ((uint8_t)43ULL));
                            if (!t67) {
                                goto gm_lb11;
                            }
                            goto gm_lb6;
                        }
gm_lb11:;
                        {
                            uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t69 = (uint8_t)(t68 == ((uint8_t)44ULL));
                            if (!t69) {
                                goto gm_lb12;
                            }
                            goto gm_lb6;
                        }
gm_lb12:;
                        {
                            uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)50ULL));
                            if (!t71) {
                                goto gm_lb13;
                            }
                            goto gm_lb6;
                        }
gm_lb13:;
                        {
                            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t73 = (uint8_t)(t72 == ((uint8_t)51ULL));
                            if (!t73) {
                                goto gm_lb14;
                            }
                            goto gm_lb6;
                        }
gm_lb14:;
                        {
                            uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t75 = (uint8_t)(t74 == ((uint8_t)7ULL));
                            if (!t75) {
                                goto gm_lb15;
                            }
                            goto gm_lb6;
                        }
gm_lb15:;
                        {
                            uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t77 = (uint8_t)(t76 == ((uint8_t)8ULL));
                            if (!t77) {
                                goto gm_lb16;
                            }
                            goto gm_lb6;
                        }
gm_lb16:;
                        {
                            uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t79 = (uint8_t)(t78 == ((uint8_t)9ULL));
                            if (!t79) {
                                goto gm_lb17;
                            }
                            goto gm_lb6;
                        }
gm_lb17:;
                        goto gm_lb5;
                    }
gm_lb6:;
                    gm_l4 = ((uint8_t)1);
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    {
                        {
                            uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t81 = (uint8_t)(t80 == ((uint8_t)5ULL));
                            if (!t81) {
                                goto gm_lb20;
                            }
                            goto gm_lb19;
                        }
gm_lb20:;
                        {
                            uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t83 = (uint8_t)(t82 == ((uint8_t)13ULL));
                            if (!t83) {
                                goto gm_lb21;
                            }
                            goto gm_lb19;
                        }
gm_lb21:;
                        {
                            uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t85 = (uint8_t)(t84 == ((uint8_t)17ULL));
                            if (!t85) {
                                goto gm_lb22;
                            }
                            goto gm_lb19;
                        }
gm_lb22:;
                        {
                            uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t87 = (uint8_t)(t86 == ((uint8_t)21ULL));
                            if (!t87) {
                                goto gm_lb23;
                            }
                            goto gm_lb19;
                        }
gm_lb23:;
                        {
                            uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t89 = (uint8_t)(t88 == ((uint8_t)6ULL));
                            if (!t89) {
                                goto gm_lb24;
                            }
                            goto gm_lb19;
                        }
gm_lb24:;
                        goto gm_lb18;
                    }
gm_lb19:;
                    gm_l4 = ((uint8_t)1);
                    goto gm_lb4;
                }
gm_lb18:;
                {
                    {
                        {
                            uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t91 = (uint8_t)(t90 == ((uint8_t)0ULL));
                            if (!t91) {
                                goto gm_lb27;
                            }
                            goto gm_lb26;
                        }
gm_lb27:;
                        {
                            uint8_t t92 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t93 = (uint8_t)(t92 == ((uint8_t)10ULL));
                            if (!t93) {
                                goto gm_lb28;
                            }
                            goto gm_lb26;
                        }
gm_lb28:;
                        {
                            uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t95 = (uint8_t)(t94 == ((uint8_t)14ULL));
                            if (!t95) {
                                goto gm_lb29;
                            }
                            goto gm_lb26;
                        }
gm_lb29:;
                        {
                            uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t97 = (uint8_t)(t96 == ((uint8_t)18ULL));
                            if (!t97) {
                                goto gm_lb30;
                            }
                            goto gm_lb26;
                        }
gm_lb30:;
                        {
                            uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t99 = (uint8_t)(t98 == ((uint8_t)1ULL));
                            if (!t99) {
                                goto gm_lb31;
                            }
                            goto gm_lb26;
                        }
gm_lb31:;
                        {
                            uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t101 = (uint8_t)(t100 == ((uint8_t)11ULL));
                            if (!t101) {
                                goto gm_lb32;
                            }
                            goto gm_lb26;
                        }
gm_lb32:;
                        {
                            uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t103 = (uint8_t)(t102 == ((uint8_t)15ULL));
                            if (!t103) {
                                goto gm_lb33;
                            }
                            goto gm_lb26;
                        }
gm_lb33:;
                        {
                            uint8_t t104 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t105 = (uint8_t)(t104 == ((uint8_t)19ULL));
                            if (!t105) {
                                goto gm_lb34;
                            }
                            goto gm_lb26;
                        }
gm_lb34:;
                        goto gm_lb25;
                    }
gm_lb26:;
                    gm_l4 = ((uint8_t)1);
                    goto gm_lb4;
                }
gm_lb25:;
                {
                    {
                        {
                            uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t107 = (uint8_t)(t106 == ((uint8_t)2ULL));
                            if (!t107) {
                                goto gm_lb37;
                            }
                            goto gm_lb36;
                        }
gm_lb37:;
                        {
                            uint8_t t108 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t109 = (uint8_t)(t108 == ((uint8_t)12ULL));
                            if (!t109) {
                                goto gm_lb38;
                            }
                            goto gm_lb36;
                        }
gm_lb38:;
                        {
                            uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t111 = (uint8_t)(t110 == ((uint8_t)16ULL));
                            if (!t111) {
                                goto gm_lb39;
                            }
                            goto gm_lb36;
                        }
gm_lb39:;
                        {
                            uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t113 = (uint8_t)(t112 == ((uint8_t)20ULL));
                            if (!t113) {
                                goto gm_lb40;
                            }
                            goto gm_lb36;
                        }
gm_lb40:;
                        {
                            uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t115 = (uint8_t)(t114 == ((uint8_t)3ULL));
                            if (!t115) {
                                goto gm_lb41;
                            }
                            goto gm_lb36;
                        }
gm_lb41:;
                        {
                            uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t117 = (uint8_t)(t116 == ((uint8_t)4ULL));
                            if (!t117) {
                                goto gm_lb42;
                            }
                            goto gm_lb36;
                        }
gm_lb42:;
                        goto gm_lb35;
                    }
gm_lb36:;
                    gm_l4 = ((uint8_t)1);
                    goto gm_lb4;
                }
gm_lb35:;
                {
                    gm_l4 = ((uint8_t)0);
                    goto gm_lb4;
                }
gm_lb43:;
                gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 88, 18);
            }
gm_lb4:;
            uint8_t t118 = gm_l4;
            gm_l3 = t118;
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb44:;
        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 86, 54);
    }
gm_lb1:;
    uint8_t t119 = gm_l3;
    F.ret = t119;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_binary_follows_jeb42bi_c(gm_t3fcbuehh3bs2 a0) { return gm_f_binary_follows_jeb42bi(&a0); }
__attribute__((aligned(4))) void gm_f_bit_from_pu2bq19(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_bit_from_pu2bq19 F;
    void * gm_l0; /* p */
    gm_tt7vn9ehj0acr gm_l3; /* chain */
    gm_ts6oqppjh0ba3 gm_l4; /* op */
    gm_tl874t2atnlh3 gm_l6; /* at */
    gm_b16_8 gm_l7; /* c */
    gm_b16_8 gm_l8; /* word */
    gm_b16_8 gm_l9; /* before */
    gm_b16_8 gm_l10; /* after */
    GM_STACK_CHECK(&F, 1688u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l13;
    gm_tt7vn9ehj0acr gm_l14;
    uint8_t gm_l15;
    gm_t9qkh0rsooc8d gm_l16;
    gm_t5asan7c3lidi gm_l17;
    {
        void * t10 = gm_l0;
        gm_t5si4verbkncp t11 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)a1));
        gm_f_shift_from_3cnaq25((void *)&gm_l13, (void *)NULL, cx, NULL, t10, &t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
    if (t12) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l13) + 8), 96);
    }
    gm_tt7vn9ehj0acr t13;
    memset(&t13, 0, sizeof t13);
    gm_l3 = t13;
    {
        for (;;) {
            void * t14 = gm_l0;
            gm_t3fcbuehh3bs2 t15;
            gm_f_kind_k239kpg((void *)&t15, t14);
            gm_tt7vn9ehj0acr t16 = gm_f_bit_op_p81j9u3(&t15);
            gm_l14 = t16;
            uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l14))[2] != 0);
            if (!t17) {
                goto gm_lb1;
            }
            gm_ts6oqppjh0ba3 t18 = GM_LD(gm_ts6oqppjh0ba3, ((uint8_t *)&gm_l14));
            gm_l4 = t18;
            {
                {
                    {
                        uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l3))[2] != 0);
                        if (t19) {
                            goto gm_lb5;
                        }
                        gm_l15 = ((uint8_t)1);
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        gm_l15 = ((uint8_t)0);
                        goto gm_lb4;
                    }
gm_lb6:;
                    gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 236, 12);
                }
gm_lb4:;
                uint8_t t20 = gm_l15;
                if (t20) {
                    gm_ts6oqppjh0ba3 t21 = gm_l4;
                    gm_tt7vn9ehj0acr t22;
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t22), t21);
                    ((uint8_t *)&t22)[2] = 1;
                    gm_l3 = t22;
                } else {
                    gm_tt7vn9ehj0acr t23 = gm_l3;
                    gm_ts6oqppjh0ba3 t24 = gm_l4;
                    gm_tt7vn9ehj0acr t25;
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t25), t24);
                    ((uint8_t *)&t25)[2] = 1;
                    uint8_t t26 = (!gm_eqcdhc1ipuua(((uint8_t *)&t23), ((uint8_t *)&t25)));
                    if (t26) {
                        void * t27 = gm_l0;
                        void * t28 = gm_l0;
                        gm_tl874t2atnlh3 t29 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t28));
                        gm_b16_8 t30;
                        GM_ST(void *, (uint8_t *)&t30, (void *)(gm_svhvj3h6g939d));
                        GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(65));
                        gm_b0_1 t31 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t27, t29, t30);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                }
                {
                    void * t32 = gm_l0;
                    gm_f_bump_q2i40re((void *)&F.l5, t32);
                }
                {
                    {
                        gm_ts6oqppjh0ba3 t33 = gm_l4;
                        gm_ts6oqppjh0ba3 t34;
                        GM_ST(uint8_t, (uint8_t *)&t34 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)7ULL));
                        gm_ts6oqppjh0ba3 t35;
                        GM_ST(uint8_t, (uint8_t *)&t35 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)8ULL));
                        gm_t9ldr1q5hn9fq t36;
                        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t36 + 0), t34);
                        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t36 + 2), t35);
                        uint8_t t37 = 0;
                        if (gm_eqbqb4gb1d92(((uint8_t *)&t36) + 0, ((uint8_t *)&t33))) t37 = 1;
                        if (gm_eqbqb4gb1d92(((uint8_t *)&t36) + 2, ((uint8_t *)&t33))) t37 = 1;
                        uint8_t t38 = (uint8_t)(t37);
                        if (!t38) {
                            goto gm_lb8;
                        }
                        void * t39 = gm_l0;
                        gm_ts6oqppjh0ba3 t40 = gm_l4;
                        uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&t40) + 0));
                        uint8_t t42 = (uint8_t)((t41 == ((uint8_t)7ULL)));
                        gm_ts6oqppjh0ba3 t43;
                        GM_ST(uint8_t, (uint8_t *)&t43 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)7ULL));
                        if (t42) {
                            gm_t9qkh0rsooc8d t44;
                            GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)7ULL));
                            gm_l16 = t44;
                        } else {
                            gm_t9qkh0rsooc8d t45;
                            GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)8ULL));
                            gm_l16 = t45;
                        }
                        gm_t9qkh0rsooc8d t46 = gm_l16;
                        uint8_t t47 = gm_f_at_54906rm(t39, t46);
                        if (!t47) {
                            goto gm_lb8;
                        }
                        void * t48 = gm_l0;
                        uint32_t t49 = gm_f_lo_fp82gt4(t48);
                        uint32_t t50 = GM_LD(uint32_t, ((((uint8_t *)&F.l5) + 32) + 8));
                        uint8_t t51 = ((t49 == t50));
                        if (!t51) {
                            goto gm_lb8;
                        }
                        gm_tl874t2atnlh3 t52 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l5) + 32));
                        void * t53 = gm_l0;
                        gm_tl874t2atnlh3 t54 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t53));
                        gm_tl874t2atnlh3 t55 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t52), GM_CONV(gm_cseahvg8v7p0vs, t54)));
                        gm_l6 = t55;
                        gm_ts6oqppjh0ba3 t56 = gm_l4;
                        uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&t56) + 0));
                        uint8_t t58 = (uint8_t)((t57 == ((uint8_t)7ULL)));
                        gm_ts6oqppjh0ba3 t59;
                        GM_ST(uint8_t, (uint8_t *)&t59 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)7ULL));
                        if (t58) {
                            gm_b16_8 t60;
                            GM_ST(void *, (uint8_t *)&t60, (void *)(gm_s1cqejvllajb6));
                            GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(2));
                            gm_l7 = t60;
                        } else {
                            gm_b16_8 t61;
                            GM_ST(void *, (uint8_t *)&t61, (void *)(gm_ssd99k9slj99i));
                            GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(2));
                            gm_l7 = t61;
                        }
                        gm_ts6oqppjh0ba3 t62 = gm_l4;
                        uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&t62) + 0));
                        uint8_t t64 = (uint8_t)((t63 == ((uint8_t)7ULL)));
                        gm_ts6oqppjh0ba3 t65;
                        GM_ST(uint8_t, (uint8_t *)&t65 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)7ULL));
                        if (t64) {
                            gm_b16_8 t66;
                            GM_ST(void *, (uint8_t *)&t66, (void *)(gm_s920dpvvv6cej));
                            GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(3));
                            gm_l8 = t66;
                        } else {
                            gm_b16_8 t67;
                            GM_ST(void *, (uint8_t *)&t67, (void *)(gm_spi47lg4tr80j));
                            GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(2));
                            gm_l8 = t67;
                        }
                        uint32_t t68 = GM_LD(uint32_t, ((((uint8_t *)&F.l2) + 80) + 8));
                        uint32_t t69 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 4));
                        uint8_t t70 = ((t68 == t69));
                        if (t70) {
                            gm_b16_8 t71;
                            GM_ST(void *, (uint8_t *)&t71, (void *)(gm_s3p0rbs9hc3lg));
                            GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(1));
                            gm_l9 = t71;
                        } else {
                            gm_b16_8 t72;
                            GM_ST(void *, (uint8_t *)&t72, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(0));
                            gm_l9 = t72;
                        }
                        {
                            void * t73 = gm_l0;
                            gm_tm4pc0emhrv1g t74;
                            gm_f_bump_q2i40re((void *)&t74, t73);
                        }
                        void * t75 = gm_l0;
                        uint32_t t76 = gm_f_lo_fp82gt4(t75);
                        uint32_t t77 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 8));
                        uint8_t t78 = ((t76 == t77));
                        if (t78) {
                            gm_b16_8 t79;
                            GM_ST(void *, (uint8_t *)&t79, (void *)(gm_s3p0rbs9hc3lg));
                            GM_ST(uintptr_t, (uint8_t *)&t79 + 8, (uintptr_t)(1));
                            gm_l10 = t79;
                        } else {
                            gm_b16_8 t80;
                            GM_ST(void *, (uint8_t *)&t80, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(0));
                            gm_l10 = t80;
                        }
                        {
                            gm_tl874t2atnlh3 t81 = gm_l6;
                            gm_b16_8 t82 = gm_l7;
                            gm_b16_8 t83 = gm_l8;
                            gm_t6j6smj7qoctu t84;
                            GM_ST(gm_b16_8, ((uint8_t *)&t84 + 0), t82);
                            GM_ST(gm_b16_8, ((uint8_t *)&t84 + 16), t83);
                            gm_b16_8 t85 = gm_f_format_5nk8afu((void *)NULL, cx, NULL, &t84);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&t85));
                            gm_t4gut2c9fj1kt t87;
                            gm_f_error_s6hn871((void *)&t87, (void *)NULL, cx, NULL, t81, t86);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l11 = t87;
                        }
                        {
                            void * t88 = (void *)((uint8_t *)&F.l11);
                            gm_b16_8 t89 = gm_l7;
                            gm_b16_8 t90 = gm_l8;
                            gm_t6j6smj7qoctu t91;
                            GM_ST(gm_b16_8, ((uint8_t *)&t91 + 0), t89);
                            GM_ST(gm_b16_8, ((uint8_t *)&t91 + 16), t90);
                            gm_b16_8 t92 = gm_f_format_gqrkfjb((void *)NULL, cx, NULL, &t91);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&t92));
                            gm_tl874t2atnlh3 t94 = gm_l6;
                            gm_b16_8 t95 = gm_l9;
                            gm_b16_8 t96 = gm_l8;
                            gm_b16_8 t97 = gm_l10;
                            gm_tfeab279c16rr t98;
                            GM_ST(gm_b16_8, ((uint8_t *)&t98 + 0), t95);
                            GM_ST(gm_b16_8, ((uint8_t *)&t98 + 16), t96);
                            GM_ST(gm_b16_8, ((uint8_t *)&t98 + 32), t97);
                            gm_b16_8 t99 = gm_f_format_dsta2ql((void *)NULL, cx, NULL, &t98);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&t99));
                            gm_b0_1 t101 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t88, t93, t94, t100);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t102 = gm_l0;
                            gm_b0_1 t103 = gm_f_fail_diag_u0q4kp3((void *)NULL, cx, NULL, t102, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l11)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                    }
gm_lb8:;
                }
gm_lb7:;
                {
                    void * t104 = gm_l0;
                    gm_f_parse_shift_jium2c6((void *)&gm_l17, (void *)NULL, cx, NULL, t104);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t105 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
                if (t105) {
                } else {
                    memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                    ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&F.l12), (((uint8_t *)&gm_l17) + 8), 96);
                }
                {
                    void * t106 = gm_l0;
                    gm_ts6oqppjh0ba3 t107 = gm_l4;
                    gm_t5si4verbkncp t108 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
                    gm_t5si4verbkncp t109 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l12));
                    gm_f_binary_41fr5r5((void *)&F.l2, (void *)NULL, cx, NULL, t106, t107, &t108, &t109);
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
        gm_t5si4verbkncp t110 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t110);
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
inline __attribute__((aligned(4))) gm_tt7vn9ehj0acr gm_f_bit_op_p81j9u3(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bit_op_p81j9u3 F;
    gm_t3fcbuehh3bs2 gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 74u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tt7vn9ehj0acr gm_l1;
    {
        {
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)8ULL));
            if (!t8) {
                goto gm_lb2;
            }
            uint8_t t9 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)7ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_ts6oqppjh0ba3 t11;
            GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)7ULL));
            gm_tt7vn9ehj0acr t12;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t12), t11);
            ((uint8_t *)&t12)[2] = 1;
            gm_l1 = t12;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)8ULL));
            if (!t14) {
                goto gm_lb3;
            }
            uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)8ULL));
            if (!t16) {
                goto gm_lb3;
            }
            gm_ts6oqppjh0ba3 t17;
            GM_ST(uint8_t, (uint8_t *)&t17 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)8ULL));
            gm_tt7vn9ehj0acr t18;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t18), t17);
            ((uint8_t *)&t18)[2] = 1;
            gm_l1 = t18;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)8ULL));
            if (!t20) {
                goto gm_lb4;
            }
            uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)9ULL));
            if (!t22) {
                goto gm_lb4;
            }
            gm_ts6oqppjh0ba3 t23;
            GM_ST(uint8_t, (uint8_t *)&t23 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)9ULL));
            gm_tt7vn9ehj0acr t24;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t24), t23);
            ((uint8_t *)&t24)[2] = 1;
            gm_l1 = t24;
            goto gm_lb1;
        }
gm_lb4:;
        {
            gm_tt7vn9ehj0acr t25;
            memset(&t25, 0, sizeof t25);
            gm_l1 = t25;
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 45, 52);
    }
gm_lb1:;
    gm_tt7vn9ehj0acr t26 = gm_l1;
    F.ret = t26;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tt7vn9ehj0acr gm_f_bit_op_p81j9u3_c(gm_t3fcbuehh3bs2 a0) { return gm_f_bit_op_p81j9u3(&a0); }
__attribute__((aligned(4))) uint8_t gm_f_can_begin_expr_rmia9bs(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_can_begin_expr_rmia9bs F;
    gm_t3fcbuehh3bs2 gm_l0; /* k */
    gm_t9qkh0rsooc8d gm_l1; /* kw */
    gm_t9qkh0rsooc8d gm_l2; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 124u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l3;
    {
        {
            {
                {
                    uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t16 = (uint8_t)(t15 == ((uint8_t)0ULL));
                    if (!t16) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t18 = (uint8_t)(t17 == ((uint8_t)1ULL));
                    if (!t18) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t20 = (uint8_t)(t19 == ((uint8_t)3ULL));
                    if (!t20) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                {
                    uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)4ULL));
                    if (!t22) {
                        goto gm_lb7;
                    }
                    goto gm_lb3;
                }
gm_lb7:;
                {
                    uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)5ULL));
                    if (!t24) {
                        goto gm_lb8;
                    }
                    goto gm_lb3;
                }
gm_lb8:;
                {
                    uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)6ULL));
                    if (!t26) {
                        goto gm_lb9;
                    }
                    goto gm_lb3;
                }
gm_lb9:;
                {
                    uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t28 = (uint8_t)(t27 == ((uint8_t)7ULL));
                    if (!t28) {
                        goto gm_lb10;
                    }
                    goto gm_lb3;
                }
gm_lb10:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l3 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)2ULL));
            if (!t30) {
                goto gm_lb11;
            }
            gm_t9qkh0rsooc8d t31 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)a0) + 8));
            gm_l1 = t31;
            gm_t9qkh0rsooc8d t32 = gm_l1;
            gm_t9qkh0rsooc8d t33;
            GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)25ULL));
            gm_t9qkh0rsooc8d t34;
            GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)10ULL));
            gm_t9qkh0rsooc8d t35;
            GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)19ULL));
            gm_t9qkh0rsooc8d t36;
            GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)11ULL));
            gm_t9qkh0rsooc8d t37;
            GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)24ULL));
            gm_t9qkh0rsooc8d t38;
            GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)27ULL));
            gm_t9qkh0rsooc8d t39;
            GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)7ULL));
            gm_t9qkh0rsooc8d t40;
            GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)5ULL));
            gm_t9qkh0rsooc8d t41;
            GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)14ULL));
            gm_t9qkh0rsooc8d t42;
            GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)13ULL));
            gm_t9qkh0rsooc8d t43;
            GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)17ULL));
            gm_t9qkh0rsooc8d t44;
            GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)31ULL));
            gm_t9qkh0rsooc8d t45;
            GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)12ULL));
            gm_t9qkh0rsooc8d t46;
            GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)23ULL));
            gm_t9qkh0rsooc8d t47;
            GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)1ULL));
            gm_t9qkh0rsooc8d t48;
            GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)2ULL));
            gm_t9qkh0rsooc8d t49;
            GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)22ULL));
            gm_t9qkh0rsooc8d t50;
            GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)26ULL));
            gm_t9qkh0rsooc8d t51;
            GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)18ULL));
            gm_tu2mo529dbflm t52;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 0), t33);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 1), t34);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 2), t35);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 3), t36);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 4), t37);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 5), t38);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 6), t39);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 7), t40);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 8), t41);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 9), t42);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 10), t43);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 11), t44);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 12), t45);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 13), t46);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 14), t47);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 15), t48);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 16), t49);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 17), t50);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 18), t51);
            uint8_t t53 = 0;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t52) + 0, ((uint8_t *)&t32))) t53 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t52) + 1, ((uint8_t *)&t32))) t53 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t52) + 2, ((uint8_t *)&t32))) t53 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t52) + 3, ((uint8_t *)&t32))) t53 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t52) + 4, ((uint8_t *)&t32))) t53 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t52) + 5, ((uint8_t *)&t32))) t53 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t52) + 6, ((uint8_t *)&t32))) t53 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t52) + 7, ((uint8_t *)&t32))) t53 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t52) + 8, ((uint8_t *)&t32))) t53 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t52) + 9, ((uint8_t *)&t32))) t53 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t52) + 10, ((uint8_t *)&t32))) t53 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t52) + 11, ((uint8_t *)&t32))) t53 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t52) + 12, ((uint8_t *)&t32))) t53 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t52) + 13, ((uint8_t *)&t32))) t53 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t52) + 14, ((uint8_t *)&t32))) t53 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t52) + 15, ((uint8_t *)&t32))) t53 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t52) + 16, ((uint8_t *)&t32))) t53 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t52) + 17, ((uint8_t *)&t32))) t53 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t52) + 18, ((uint8_t *)&t32))) t53 = 1;
            uint8_t t54 = (uint8_t)(t53);
            gm_l3 = t54;
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t56 = (uint8_t)(t55 == ((uint8_t)8ULL));
            if (!t56) {
                goto gm_lb12;
            }
            gm_t9qkh0rsooc8d t57 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)a0) + 8));
            gm_l2 = t57;
            gm_t9qkh0rsooc8d t58 = gm_l2;
            gm_t9qkh0rsooc8d t59;
            GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)62ULL));
            gm_t9qkh0rsooc8d t60;
            GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)64ULL));
            gm_t9qkh0rsooc8d t61;
            GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)59ULL));
            gm_t9qkh0rsooc8d t62;
            GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)1ULL));
            gm_t9qkh0rsooc8d t63;
            GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)9ULL));
            gm_t9qkh0rsooc8d t64;
            GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)7ULL));
            gm_t9qkh0rsooc8d t65;
            GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)46ULL));
            gm_t9qkh0rsooc8d t66;
            GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)45ULL));
            gm_t9qkh0rsooc8d t67;
            GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)47ULL));
            gm_t9qkh0rsooc8d t68;
            GM_ST(uint8_t, ((uint8_t *)&t68 + 0), ((uint8_t)53ULL));
            gm_tfh78knfg7urq t69;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t69 + 0), t59);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t69 + 1), t60);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t69 + 2), t61);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t69 + 3), t62);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t69 + 4), t63);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t69 + 5), t64);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t69 + 6), t65);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t69 + 7), t66);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t69 + 8), t67);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t69 + 9), t68);
            uint8_t t70 = 0;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t69) + 0, ((uint8_t *)&t58))) t70 = 1;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t69) + 1, ((uint8_t *)&t58))) t70 = 1;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t69) + 2, ((uint8_t *)&t58))) t70 = 1;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t69) + 3, ((uint8_t *)&t58))) t70 = 1;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t69) + 4, ((uint8_t *)&t58))) t70 = 1;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t69) + 5, ((uint8_t *)&t58))) t70 = 1;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t69) + 6, ((uint8_t *)&t58))) t70 = 1;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t69) + 7, ((uint8_t *)&t58))) t70 = 1;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t69) + 8, ((uint8_t *)&t58))) t70 = 1;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t69) + 9, ((uint8_t *)&t58))) t70 = 1;
            uint8_t t71 = (uint8_t)(t70);
            gm_l3 = t71;
            goto gm_lb1;
        }
gm_lb12:;
        {
            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t73 = (uint8_t)(t72 == ((uint8_t)9ULL));
            if (!t73) {
                goto gm_lb13;
            }
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb13:;
        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 5, 54);
    }
gm_lb1:;
    uint8_t t74 = gm_l3;
    F.ret = t74;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_can_begin_expr_rmia9bs_c(gm_t3fcbuehh3bs2 a0) { return gm_f_can_begin_expr_rmia9bs(&a0); }
inline __attribute__((aligned(4))) uint8_t gm_f_can_begin_type_a3rjrm7(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_can_begin_type_a3rjrm7 F;
    gm_t3fcbuehh3bs2 gm_l0; /* k */
    gm_t9qkh0rsooc8d gm_l1; /* kw */
    gm_t9qkh0rsooc8d gm_l2; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l3;
    {
        {
            {
                {
                    uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
                    if (!t11) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t13 = (uint8_t)(t12 == ((uint8_t)7ULL));
                    if (!t13) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l3 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)2ULL));
            if (!t15) {
                goto gm_lb6;
            }
            gm_t9qkh0rsooc8d t16 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)a0) + 8));
            gm_l1 = t16;
            gm_t9qkh0rsooc8d t17 = gm_l1;
            gm_t9qkh0rsooc8d t18;
            GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)11ULL));
            gm_t9qkh0rsooc8d t19;
            GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)24ULL));
            gm_t9qkh0rsooc8d t20;
            GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)27ULL));
            gm_t9qkh0rsooc8d t21;
            GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)7ULL));
            gm_t9qkh0rsooc8d t22;
            GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)5ULL));
            gm_t724v60om7sh5 t23;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t23 + 0), t18);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t23 + 1), t19);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t23 + 2), t20);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t23 + 3), t21);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t23 + 4), t22);
            uint8_t t24 = 0;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t23) + 0, ((uint8_t *)&t17))) t24 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t23) + 1, ((uint8_t *)&t17))) t24 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t23) + 2, ((uint8_t *)&t17))) t24 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t23) + 3, ((uint8_t *)&t17))) t24 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t23) + 4, ((uint8_t *)&t17))) t24 = 1;
            uint8_t t25 = (uint8_t)(t24);
            gm_l3 = t25;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)8ULL));
            if (!t27) {
                goto gm_lb7;
            }
            gm_t9qkh0rsooc8d t28 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)a0) + 8));
            gm_l2 = t28;
            gm_t9qkh0rsooc8d t29 = gm_l2;
            gm_t9qkh0rsooc8d t30;
            GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)45ULL));
            gm_t9qkh0rsooc8d t31;
            GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)47ULL));
            gm_t9qkh0rsooc8d t32;
            GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)64ULL));
            gm_t9qkh0rsooc8d t33;
            GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)62ULL));
            gm_t8d5d2ep1fo6t t34;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 0), t30);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 1), t31);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 2), t32);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 3), t33);
            uint8_t t35 = 0;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t34) + 0, ((uint8_t *)&t29))) t35 = 1;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t34) + 1, ((uint8_t *)&t29))) t35 = 1;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t34) + 2, ((uint8_t *)&t29))) t35 = 1;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t34) + 3, ((uint8_t *)&t29))) t35 = 1;
            uint8_t t36 = (uint8_t)(t35);
            gm_l3 = t36;
            goto gm_lb1;
        }
gm_lb7:;
        {
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 23, 54);
    }
gm_lb1:;
    uint8_t t37 = gm_l3;
    F.ret = t37;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_can_begin_type_a3rjrm7_c(gm_t3fcbuehh3bs2 a0) { return gm_f_can_begin_type_a3rjrm7(&a0); }
inline __attribute__((aligned(4))) uint8_t gm_f_case_block_ahead_aoragsv(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_case_block_ahead_aoragsv F;
    void * gm_l0; /* p */
    uint64_t gm_l2; /* before */
    uint8_t gm_l3; /* found */
    GM_STACK_CHECK(&F, 287u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l4;
    gm_tdr614s65srq8 gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    {
        void * t5 = gm_l0;
        gm_f_snapshot_g4eb69q((void *)&F.l1, t5);
    }
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, (((uint8_t *)t6) + 64));
    gm_f_suppress_sdgq6qj(t7);
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t8) + 136));
    gm_l2 = t9;
    {
        void * t10 = gm_l0;
        gm_tm4pc0emhrv1g t11;
        gm_f_bump_q2i40re((void *)&t11, t10);
    }
    gm_l3 = ((uint8_t)0);
    {
        void * t12 = gm_l0;
        gm_f_parse_pattern_mggn9o4((void *)&gm_l5, (void *)NULL, cx, NULL, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
            if (t13) {
                goto gm_lb2;
            }
            gm_l4 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 864, 8);
    }
gm_lb1:;
    uint8_t t14 = gm_l4;
    if (t14) {
        void * t15 = gm_l0;
        uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)t15) + 136));
        uint64_t t17 = gm_l2;
        uint8_t t18 = ((t16 == t17));
        if (t18) {
            void * t19 = gm_l0;
            gm_t9qkh0rsooc8d t20;
            GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)60ULL));
            uint8_t t21 = gm_f_at_54906rm(t19, t20);
            if (t21) {
                gm_l7 = ((uint8_t)1);
            } else {
                void * t22 = gm_l0;
                gm_b16_8 t23;
                GM_ST(void *, (uint8_t *)&t23, (void *)(gm_smglbbtmdmip2));
                GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(5));
                uint8_t t24 = gm_f_at_word_18dnh5f(t22, t23);
                gm_l7 = t24;
            }
            uint8_t t25 = gm_l7;
            gm_l6 = t25;
        } else {
            gm_l6 = ((uint8_t)0);
        }
        uint8_t t26 = gm_l6;
        gm_l3 = t26;
    }
    void * t27 = gm_l0;
    void * t28 = GM_LD(void *, (((uint8_t *)t27) + 64));
    gm_f_unsuppress_722t1fb(t28);
    {
        void * t29 = gm_l0;
        gm_f_restore_12su1qd(t29, &(*(gm_tjhb0nuou5gid *)((uint8_t *)&F.l1)));
    }
    uint8_t t30 = gm_l3;
    F.ret = t30;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tt7vn9ehj0acr gm_f_cmp_op_9gj7im4(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_cmp_op_9gj7im4 F;
    gm_t3fcbuehh3bs2 gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 119u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tt7vn9ehj0acr gm_l1;
    {
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)2ULL));
            if (!t13) {
                goto gm_lb2;
            }
            uint8_t t14 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)16ULL));
            if (!t15) {
                goto gm_lb2;
            }
            gm_ts6oqppjh0ba3 t16;
            GM_ST(uint8_t, (uint8_t *)&t16 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)12ULL));
            gm_tt7vn9ehj0acr t17;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t17), t16);
            ((uint8_t *)&t17)[2] = 1;
            gm_l1 = t17;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)2ULL));
            if (!t19) {
                goto gm_lb3;
            }
            uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)15ULL));
            if (!t21) {
                goto gm_lb3;
            }
            gm_ts6oqppjh0ba3 t22;
            GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)14ULL));
            gm_tt7vn9ehj0acr t23;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t23), t22);
            ((uint8_t *)&t23)[2] = 1;
            gm_l1 = t23;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)8ULL));
            if (!t25) {
                goto gm_lb4;
            }
            uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)68ULL));
            if (!t27) {
                goto gm_lb4;
            }
            gm_ts6oqppjh0ba3 t28;
            GM_ST(uint8_t, (uint8_t *)&t28 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)13ULL));
            gm_tt7vn9ehj0acr t29;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t29), t28);
            ((uint8_t *)&t29)[2] = 1;
            gm_l1 = t29;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)8ULL));
            if (!t31) {
                goto gm_lb5;
            }
            uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)69ULL));
            if (!t33) {
                goto gm_lb5;
            }
            gm_ts6oqppjh0ba3 t34;
            GM_ST(uint8_t, (uint8_t *)&t34 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)15ULL));
            gm_tt7vn9ehj0acr t35;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t35), t34);
            ((uint8_t *)&t35)[2] = 1;
            gm_l1 = t35;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)8ULL));
            if (!t37) {
                goto gm_lb6;
            }
            uint8_t t38 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)41ULL));
            if (!t39) {
                goto gm_lb6;
            }
            gm_ts6oqppjh0ba3 t40;
            GM_ST(uint8_t, (uint8_t *)&t40 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)16ULL));
            gm_tt7vn9ehj0acr t41;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t41), t40);
            ((uint8_t *)&t41)[2] = 1;
            gm_l1 = t41;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)8ULL));
            if (!t43) {
                goto gm_lb7;
            }
            uint8_t t44 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)42ULL));
            if (!t45) {
                goto gm_lb7;
            }
            gm_ts6oqppjh0ba3 t46;
            GM_ST(uint8_t, (uint8_t *)&t46 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)17ULL));
            gm_tt7vn9ehj0acr t47;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t47), t46);
            ((uint8_t *)&t47)[2] = 1;
            gm_l1 = t47;
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)8ULL));
            if (!t49) {
                goto gm_lb8;
            }
            uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t51 = (uint8_t)(t50 == ((uint8_t)43ULL));
            if (!t51) {
                goto gm_lb8;
            }
            gm_ts6oqppjh0ba3 t52;
            GM_ST(uint8_t, (uint8_t *)&t52 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)18ULL));
            gm_tt7vn9ehj0acr t53;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t53), t52);
            ((uint8_t *)&t53)[2] = 1;
            gm_l1 = t53;
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t55 = (uint8_t)(t54 == ((uint8_t)8ULL));
            if (!t55) {
                goto gm_lb9;
            }
            uint8_t t56 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)44ULL));
            if (!t57) {
                goto gm_lb9;
            }
            gm_ts6oqppjh0ba3 t58;
            GM_ST(uint8_t, (uint8_t *)&t58 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)19ULL));
            gm_tt7vn9ehj0acr t59;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t59), t58);
            ((uint8_t *)&t59)[2] = 1;
            gm_l1 = t59;
            goto gm_lb1;
        }
gm_lb9:;
        {
            gm_tt7vn9ehj0acr t60;
            memset(&t60, 0, sizeof t60);
            gm_l1 = t60;
            goto gm_lb1;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 33, 52);
    }
gm_lb1:;
    gm_tt7vn9ehj0acr t61 = gm_l1;
    F.ret = t61;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tt7vn9ehj0acr gm_f_cmp_op_9gj7im4_c(gm_t3fcbuehh3bs2 a0) { return gm_f_cmp_op_9gj7im4(&a0); }
inline __attribute__((aligned(4))) uint8_t gm_f_declaration_at_fkr3fjr(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_declaration_at_fkr3fjr F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* n */
    gm_b16_8 gm_l2; /* name */
    gm_t3fcbuehh3bs2 gm_l3; /* next */
    GM_STACK_CHECK_SHALLOW(&F, 516u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    gm_t3fcbuehh3bs2 gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    {
        {
            {
                void * t10 = gm_l0;
                uint64_t t11 = gm_l1;
                gm_f_nth_c0r2nvs((void *)&gm_l5, t10, t11);
            }
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)0ULL));
            if (!t13) {
                goto gm_lb2;
            }
            gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
            gm_l2 = t14;
            {
                void * t15 = gm_l0;
                uint64_t t16 = gm_l1;
                uint64_t r17; bool o18 = __builtin_add_overflow(t16, ((uint64_t)1ULL), &r17);
                if (o18) gm_trap("integer overflow in `+`", gm_src0dtioet3p4f6, 443, 19);
                uint64_t t19 = r17;
                gm_f_nth_c0r2nvs((void *)&gm_l3, t15, t19);
            }
            {
                gm_t9qkh0rsooc8d t20;
                GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)54ULL));
                gm_t9qkh0rsooc8d t21;
                GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)55ULL));
                gm_t9qkh0rsooc8d t22;
                GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)56ULL));
                gm_t3fcbuehh3bs2 t23;
                GM_ST(uint8_t, (uint8_t *)&t23 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t23 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t23 + 4, 0);
                GM_ST(uint8_t, (uint8_t *)&t23 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t23 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t23 + 12, 0);
                GM_ST(uint64_t, (uint8_t *)&t23 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t23 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)8ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t23 + 8), t20);
                gm_t3fcbuehh3bs2 t24;
                GM_ST(uint8_t, (uint8_t *)&t24 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t24 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t24 + 4, 0);
                GM_ST(uint8_t, (uint8_t *)&t24 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t24 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t24 + 12, 0);
                GM_ST(uint64_t, (uint8_t *)&t24 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t24 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)8ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t24 + 8), t21);
                gm_t3fcbuehh3bs2 t25;
                GM_ST(uint8_t, (uint8_t *)&t25 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t25 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t25 + 4, 0);
                GM_ST(uint8_t, (uint8_t *)&t25 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t25 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t25 + 12, 0);
                GM_ST(uint64_t, (uint8_t *)&t25 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t25 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)8ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t25 + 8), t22);
                gm_t41cj6gvba3r8 t26;
                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t26 + 0), t23);
                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t26 + 32), t24);
                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t26 + 64), t25);
                gm_t3fcbuehh3bs2 t27 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l3));
                uint8_t t28 = 0;
                if (gm_eqt7ftn1841u(((uint8_t *)&t26) + 0, ((uint8_t *)&t27))) t28 = 1;
                if (gm_eqt7ftn1841u(((uint8_t *)&t26) + 32, ((uint8_t *)&t27))) t28 = 1;
                if (gm_eqt7ftn1841u(((uint8_t *)&t26) + 64, ((uint8_t *)&t27))) t28 = 1;
                uint8_t t29 = (uint8_t)(t28);
                if (t29) {
                    F.ret = ((uint8_t)1);
                    goto gm_fret;
                }
            }
            {
                gm_b16_8 t30 = gm_l2;
                gm_b16_8 t31;
                GM_ST(void *, (uint8_t *)&t31, (void *)(gm_s9r64t1166q1f));
                GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(4));
                gm_b16_8 t32;
                GM_ST(void *, (uint8_t *)&t32, (void *)(gm_srfagufvviad7));
                GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(5));
                gm_t6j6smj7qoctu t33;
                GM_ST(gm_b16_8, ((uint8_t *)&t33 + 0), t31);
                GM_ST(gm_b16_8, ((uint8_t *)&t33 + 16), t32);
                uint8_t t34 = 0;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t33) + 0, ((uint8_t *)&t30))) t34 = 1;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t33) + 16, ((uint8_t *)&t30))) t34 = 1;
                uint8_t t35 = (uint8_t)(t34);
                if (t35) {
                    {
                        {
                            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)5ULL));
                            if (!t37) {
                                goto gm_lb4;
                            }
                            gm_l8 = ((uint8_t)1);
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            gm_l8 = ((uint8_t)0);
                            goto gm_lb3;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 445, 43);
                    }
gm_lb3:;
                    uint8_t t38 = gm_l8;
                    gm_l7 = t38;
                } else {
                    gm_l7 = ((uint8_t)0);
                }
            }
            uint8_t t39 = gm_l7;
            if (t39) {
                gm_l6 = ((uint8_t)1);
            } else {
                gm_b16_8 t40 = gm_l2;
                gm_b16_8 t41;
                GM_ST(void *, (uint8_t *)&t41, (void *)(gm_sic5vsema0r36));
                GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(7));
                uint8_t t42 = (gm_eq0iqiubfm7e(((uint8_t *)&t40), ((uint8_t *)&t41)));
                if (t42) {
                    {
                        {
                            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)0ULL));
                            if (!t44) {
                                goto gm_lb7;
                            }
                            gm_l10 = ((uint8_t)1);
                            goto gm_lb6;
                        }
gm_lb7:;
                        {
                            gm_l10 = ((uint8_t)0);
                            goto gm_lb6;
                        }
gm_lb8:;
                        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 445, 86);
                    }
gm_lb6:;
                    uint8_t t45 = gm_l10;
                    gm_l9 = t45;
                } else {
                    gm_l9 = ((uint8_t)0);
                }
                uint8_t t46 = gm_l9;
                gm_l6 = t46;
            }
            uint8_t t47 = gm_l6;
            F.ret = t47;
            goto gm_fret;
            gm_l4 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l4 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t48 = gm_l4;
    F.ret = t48;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_deny_in_head_06d9o22(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_eat_label_7eokqmm(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_eat_label_7eokqmm F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* sym */
    GM_STACK_CHECK_SHALLOW(&F, 280u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t1s75i08qtptd gm_l2;
    gm_t3fcbuehh3bs2 gm_l3;
    gm_tm4pc0emhrv1g gm_l4;
    {
        {
            {
                void * t4 = gm_l0;
                gm_f_kind_k239kpg((void *)&gm_l3, t4);
            }
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)0ULL));
            if (!t6) {
                goto gm_lb2;
            }
            gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l3) + 8));
            gm_l1 = t7;
            gm_b16_8 t8 = gm_l1;
            void * t9 = gm_l0;
            gm_b16_8 t10 = GM_LD(gm_b16_8, (((uint8_t *)t9) + 88));
            uint8_t t11 = 0;
            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t10) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t10))) + i * 16, ((uint8_t *)&t8))) { t11 = 1; break; }
            uint8_t t12 = (uint8_t)(!t11);
            if (t12) {
                memset(&(*(gm_t1s75i08qtptd *)gm_out), 0, sizeof (*(gm_t1s75i08qtptd *)gm_out));
                goto gm_fdone;
            }
            {
                gm_b16_8 t13 = gm_l1;
                void * t14 = gm_l0;
                gm_f_bump_q2i40re((void *)&gm_l4, t14);
                gm_tl874t2atnlh3 t15 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l4) + 32));
                gm_t08olq97rscn3 t16;
                GM_ST(uint32_t, (uint8_t *)&t16 + 28, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t13);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t16 + 16), t15);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1s75i08qtptd *)gm_out) + 33, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1s75i08qtptd *)gm_out) + 34, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1s75i08qtptd *)gm_out) + 36, 0);
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t1s75i08qtptd *)gm_out)), t16);
                ((uint8_t *)&(*(gm_t1s75i08qtptd *)gm_out))[32] = 1;
                goto gm_fdone;
            }
            gm_l2 = GM_ZERO(gm_t1s75i08qtptd);
            goto gm_lb1;
        }
gm_lb2:;
        memset(&(*(gm_t1s75i08qtptd *)gm_out), 0, sizeof (*(gm_t1s75i08qtptd *)gm_out));
        goto gm_fdone;
        gm_l2 = GM_ZERO(gm_t1s75i08qtptd);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 40);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_t1s75i08qtptd gm_f_eat_label_7eokqmm_c(void * a0) { gm_t1s75i08qtptd gm_r; gm_f_eat_label_7eokqmm(&gm_r, a0); return gm_r; }
inline __attribute__((aligned(4))) uint8_t gm_f_ends_expr_after_name_5t7p9lg(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ends_expr_after_name_5t7p9lg F;
    gm_t3fcbuehh3bs2 gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l1;
    {
        {
            {
                {
                    uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t14 = (uint8_t)(t13 == ((uint8_t)0ULL));
                    if (!t14) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t16 = (uint8_t)(t15 == ((uint8_t)3ULL));
                    if (!t16) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t18 = (uint8_t)(t17 == ((uint8_t)4ULL));
                    if (!t18) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                {
                    uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t20 = (uint8_t)(t19 == ((uint8_t)5ULL));
                    if (!t20) {
                        goto gm_lb7;
                    }
                    goto gm_lb3;
                }
gm_lb7:;
                {
                    uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)2ULL));
                    if (!t22) {
                        goto gm_lb8;
                    }
                    uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)19ULL));
                    if (!t24) {
                        goto gm_lb8;
                    }
                    goto gm_lb3;
                }
gm_lb8:;
                {
                    uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)2ULL));
                    if (!t26) {
                        goto gm_lb9;
                    }
                    uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
                    uint8_t t28 = (uint8_t)(t27 == ((uint8_t)25ULL));
                    if (!t28) {
                        goto gm_lb9;
                    }
                    goto gm_lb3;
                }
gm_lb9:;
                {
                    uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t30 = (uint8_t)(t29 == ((uint8_t)2ULL));
                    if (!t30) {
                        goto gm_lb10;
                    }
                    uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
                    uint8_t t32 = (uint8_t)(t31 == ((uint8_t)10ULL));
                    if (!t32) {
                        goto gm_lb10;
                    }
                    goto gm_lb3;
                }
gm_lb10:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l1 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l1 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 754, 60);
    }
gm_lb1:;
    uint8_t t33 = gm_l1;
    F.ret = t33;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_ends_expr_after_name_5t7p9lg_c(gm_t3fcbuehh3bs2 a0) { return gm_f_ends_expr_after_name_5t7p9lg(&a0); }
extern __attribute__((aligned(4))) void gm_f_fn_kt31cil(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void * gm_f_generic_type_function_r93le2n(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_generic_type_function_r93le2n F;
    void * gm_l0; /* init */
    void * gm_l1; /* f */
    void * gm_l2; /* ret */
    gm_t08olq97rscn3 gm_l3; /* r */
    void * gm_l4; /* body */
    void * gm_l5; /* t */
    gm_b16_8 gm_l6; /* attrs */
    void * gm_l7; /* inner */
    void * gm_l8; /* t */
    GM_STACK_CHECK(&F, 796u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * gm_l9;
    void * gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    void * gm_l14;
    void * gm_l15;
    void * gm_l16;
    {
        {
            void * t15 = gm_l0;
            uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)35ULL));
            if (!t17) {
                goto gm_lb2;
            }
            void * t18 = GM_LD(void *, ((((uint8_t *)t15) + 8) + 8));
            gm_l1 = t18;
            void * t19 = gm_l1;
            uint8_t t20 = (uint8_t)(GM_LD(void *, (((uint8_t *)t19) + 24)) != 0);
            if (t20) {
                void * t21 = GM_LD(void *, (((uint8_t *)t19) + 24));
                gm_l2 = t21;
            } else {
                void * t22 = gm_l0;
                F.ret = t22;
                goto gm_fret;
            }
            {
                {
                    void * t23 = gm_l2;
                    uint8_t t24 = GM_LD(uint8_t, ((((uint8_t *)t23) + 8) + 0));
                    uint8_t t25 = (uint8_t)(t24 == ((uint8_t)6ULL));
                    if (!t25) {
                        goto gm_lb4;
                    }
                    memmove(((uint8_t *)&gm_l3), ((((uint8_t *)t23) + 8) + 8), 32);
                    gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                    gm_b16_8 t27;
                    GM_ST(void *, (uint8_t *)&t27, (void *)(gm_s2737i1iq57nf));
                    GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(4));
                    uint8_t t28 = (!gm_eq0iqiubfm7e(((uint8_t *)&t26), ((uint8_t *)&t27)));
                    if (t28) {
                        gm_l12 = ((uint8_t)1);
                    } else {
                        void * t29 = gm_l1;
                        {
                            {
                                uint8_t t30 = (uint8_t)(((((uint8_t *)t29) + 32))[16] != 0);
                                if (t30) {
                                    goto gm_lb6;
                                }
                                gm_l13 = ((uint8_t)0);
                                goto gm_lb5;
                            }
gm_lb6:;
                            {
                                gm_l13 = ((uint8_t)1);
                                goto gm_lb5;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 926, 32);
                        }
gm_lb5:;
                        uint8_t t31 = gm_l13;
                        gm_l12 = t31;
                    }
                    uint8_t t32 = gm_l12;
                    if (t32) {
                        gm_l11 = ((uint8_t)1);
                    } else {
                        void * t33 = gm_l1;
                        uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)t33) + 16));
                        gm_l11 = t34;
                    }
                    uint8_t t35 = gm_l11;
                    if (t35) {
                        void * t36 = gm_l0;
                        F.ret = t36;
                        goto gm_fret;
                    }
                    {
                        {
                            void * t37 = gm_l1;
                            uint8_t t38 = GM_LD(uint8_t, ((((uint8_t *)t37) + 88) + 0));
                            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)1ULL));
                            if (!t39) {
                                goto gm_lb9;
                            }
                            void * t40 = GM_LD(void *, ((((uint8_t *)t37) + 88) + 8));
                            gm_l4 = t40;
                            {
                                {
                                    void * t41 = gm_l4;
                                    void * t42 = gm_l1;
                                    gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)t42));
                                    void * t44 = gm_l1;
                                    gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)t44) + 72));
                                    void * t46 = gm_f_with_type_params_dmc83ba((void *)NULL, cx, NULL, t41, t43, t45);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l15 = t46;
                                    uint8_t t47 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l15)) != 0);
                                    if (!t47) {
                                        goto gm_lb11;
                                    }
                                    void * t48 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                    gm_l5 = t48;
                                    void * t49 = gm_l5;
                                    F.ret = t49;
                                    goto gm_fret;
                                }
gm_lb11:;
                            }
gm_lb10:;
                            {
                                {
                                    void * t50 = gm_l4;
                                    uint8_t t51 = GM_LD(uint8_t, ((((uint8_t *)t50) + 8) + 0));
                                    uint8_t t52 = (uint8_t)(t51 == ((uint8_t)34ULL));
                                    if (!t52) {
                                        goto gm_lb13;
                                    }
                                    gm_b16_8 t53 = GM_LD(gm_b16_8, ((((uint8_t *)t50) + 8) + 8));
                                    gm_l6 = t53;
                                    void * t54 = GM_LD(void *, (((((uint8_t *)t50) + 8) + 8) + 16));
                                    gm_l7 = t54;
                                    void * t55 = gm_l7;
                                    void * t56 = gm_l1;
                                    gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)t56));
                                    void * t58 = gm_l1;
                                    gm_b16_8 t59 = GM_LD(gm_b16_8, (((uint8_t *)t58) + 72));
                                    void * t60 = gm_f_with_type_params_dmc83ba((void *)NULL, cx, NULL, t55, t57, t59);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l16 = t60;
                                    uint8_t t61 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l16)) != 0);
                                    if (!t61) {
                                        goto gm_lb13;
                                    }
                                    void * t62 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                    gm_l8 = t62;
                                    {
                                        void * t63 = gm_l4;
                                        uint32_t t64 = GM_LD(uint32_t, ((uint8_t *)t63));
                                        gm_b16_8 t65 = gm_l6;
                                        void * t66 = gm_l8;
                                        gm_tpe1hv3fekn05 t67;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 0), t65);
                                        GM_ST(void *, ((uint8_t *)&t67 + 16), t66);
                                        void * t68 = gm_l4;
                                        gm_tl874t2atnlh3 t69 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t68) + 80));
                                        gm_tgred596vnmpr t70;
                                        memset(&t70, 0, sizeof t70);
                                        GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)34ULL));
                                        GM_ST(gm_tpe1hv3fekn05, ((uint8_t *)&t70 + 8), t67);
                                        gm_t5si4verbkncp t71;
                                        GM_ST(uint32_t, (uint8_t *)&t71 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t71 + 92, 0);
                                        GM_ST(uint32_t, ((uint8_t *)&t71 + 0), t64);
                                        GM_ST(gm_tgred596vnmpr, ((uint8_t *)&t71 + 8), t70);
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t71 + 80), t69);
                                        void * t72 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &t71);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t72;
                                        goto gm_fret;
                                    }
                                }
gm_lb13:;
                            }
gm_lb12:;
                            void * t73 = gm_l0;
                            F.ret = t73;
                            goto gm_fret;
                            gm_l14 = ((void *)0);
                            goto gm_lb8;
                        }
gm_lb9:;
                        void * t74 = gm_l0;
                        F.ret = t74;
                        goto gm_fret;
                        gm_l14 = ((void *)0);
                    }
gm_lb8:;
                    void * t75 = gm_l14;
                    gm_l10 = t75;
                    goto gm_lb3;
                }
gm_lb4:;
                void * t76 = gm_l0;
                F.ret = t76;
                goto gm_fret;
                gm_l10 = ((void *)0);
            }
gm_lb3:;
            void * t77 = gm_l10;
            gm_l9 = t77;
            goto gm_lb1;
        }
gm_lb2:;
        void * t78 = gm_l0;
        F.ret = t78;
        goto gm_fret;
        gm_l9 = ((void *)0);
    }
gm_lb1:;
    void * t79 = gm_l9;
    F.ret = t79;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_arith_l6b4tpf(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_arith_l6b4tpf F;
    void * gm_l0; /* e */
    gm_ts6oqppjh0ba3 gm_l1; /* op */
    GM_STACK_CHECK_SHALLOW(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    uint8_t gm_l3;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    void * t14 = gm_l0;
    {
        {
            uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)t14) + 8) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)13ULL));
            if (!t16) {
                goto gm_lb2;
            }
            gm_ts6oqppjh0ba3 t17 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t14) + 8) + 8));
            gm_l1 = t17;
            {
                {
                    uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t19 = (uint8_t)(t18 == ((uint8_t)0ULL));
                    if (!t19) {
                        goto gm_lb4;
                    }
                    gm_l6 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l6 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 100, 26);
            }
gm_lb3:;
            uint8_t t20 = gm_l6;
            if (t20) {
                gm_l5 = ((uint8_t)1);
            } else {
                {
                    {
                        uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t22 = (uint8_t)(t21 == ((uint8_t)1ULL));
                        if (!t22) {
                            goto gm_lb7;
                        }
                        gm_l7 = ((uint8_t)1);
                        goto gm_lb6;
                    }
gm_lb7:;
                    {
                        gm_l7 = ((uint8_t)0);
                        goto gm_lb6;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 100, 43);
                }
gm_lb6:;
                uint8_t t23 = gm_l7;
                gm_l5 = t23;
            }
            uint8_t t24 = gm_l5;
            if (t24) {
                gm_l4 = ((uint8_t)1);
            } else {
                {
                    {
                        uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t26 = (uint8_t)(t25 == ((uint8_t)2ULL));
                        if (!t26) {
                            goto gm_lb10;
                        }
                        gm_l8 = ((uint8_t)1);
                        goto gm_lb9;
                    }
gm_lb10:;
                    {
                        gm_l8 = ((uint8_t)0);
                        goto gm_lb9;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 100, 60);
                }
gm_lb9:;
                uint8_t t27 = gm_l8;
                gm_l4 = t27;
            }
            uint8_t t28 = gm_l4;
            if (t28) {
                gm_l3 = ((uint8_t)1);
            } else {
                gm_ts6oqppjh0ba3 t29 = gm_l1;
                gm_ts6oqppjh0ba3 t30;
                GM_ST(uint8_t, (uint8_t *)&t30 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)4ULL));
                gm_ts6oqppjh0ba3 t31;
                GM_ST(uint8_t, (uint8_t *)&t31 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)5ULL));
                gm_t9ldr1q5hn9fq t32;
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t32 + 0), t30);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t32 + 2), t31);
                uint8_t t33 = 0;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t32) + 0, ((uint8_t *)&t29))) t33 = 1;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t32) + 2, ((uint8_t *)&t29))) t33 = 1;
                uint8_t t34 = (uint8_t)(t33);
                gm_l3 = t34;
            }
            uint8_t t35 = gm_l3;
            gm_l2 = t35;
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb12:;
        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 99, 47);
    }
gm_lb1:;
    uint8_t t36 = gm_l2;
    F.ret = t36;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_relational_n3goics(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_relational_n3goics F;
    gm_t3fcbuehh3bs2 gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 328u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t9qkh0rsooc8d t2;
    GM_ST(uint8_t, ((uint8_t *)&t2 + 0), ((uint8_t)41ULL));
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)42ULL));
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)43ULL));
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)44ULL));
    gm_t3fcbuehh3bs2 t6;
    GM_ST(uint8_t, (uint8_t *)&t6 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t6 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t6 + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&t6 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t6 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t6 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t6 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t6 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)8ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t6 + 8), t2);
    gm_t3fcbuehh3bs2 t7;
    GM_ST(uint8_t, (uint8_t *)&t7 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t7 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t7 + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&t7 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t7 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t7 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t7 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t7 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)8ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t7 + 8), t3);
    gm_t3fcbuehh3bs2 t8;
    GM_ST(uint8_t, (uint8_t *)&t8 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t8 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t8 + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&t8 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t8 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t8 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t8 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t8 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)8ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t8 + 8), t4);
    gm_t3fcbuehh3bs2 t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&t9 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)8ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t9 + 8), t5);
    gm_t72hb7duiv9b4 t10;
    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t10 + 0), t6);
    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t10 + 32), t7);
    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t10 + 64), t8);
    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t10 + 96), t9);
    gm_t3fcbuehh3bs2 t11 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)a0));
    uint8_t t12 = 0;
    if (gm_eqt7ftn1841u(((uint8_t *)&t10) + 0, ((uint8_t *)&t11))) t12 = 1;
    if (gm_eqt7ftn1841u(((uint8_t *)&t10) + 32, ((uint8_t *)&t11))) t12 = 1;
    if (gm_eqt7ftn1841u(((uint8_t *)&t10) + 64, ((uint8_t *)&t11))) t12 = 1;
    if (gm_eqt7ftn1841u(((uint8_t *)&t10) + 96, ((uint8_t *)&t11))) t12 = 1;
    uint8_t t13 = (uint8_t)(t12);
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_is_relational_n3goics_c(gm_t3fcbuehh3bs2 a0) { return gm_f_is_relational_n3goics(&a0); }
inline __attribute__((aligned(4))) void gm_f_mul_from_mlskgvm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_mul_from_mlskgvm F;
    void * gm_l0; /* p */
    gm_ts6oqppjh0ba3 gm_l3; /* op */
    GM_STACK_CHECK(&F, 526u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tt7vn9ehj0acr gm_l5;
    gm_t5asan7c3lidi gm_l6;
    {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)a1), 96);
    }
    {
        for (;;) {
            void * t5 = gm_l0;
            gm_t3fcbuehh3bs2 t6;
            gm_f_kind_k239kpg((void *)&t6, t5);
            gm_tt7vn9ehj0acr t7 = gm_f_mul_op_ab6loj8(&t6);
            gm_l5 = t7;
            uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l5))[2] != 0);
            if (!t8) {
                goto gm_lb1;
            }
            gm_ts6oqppjh0ba3 t9 = GM_LD(gm_ts6oqppjh0ba3, ((uint8_t *)&gm_l5));
            gm_l3 = t9;
            {
                {
                    void * t10 = gm_l0;
                    gm_tm4pc0emhrv1g t11;
                    gm_f_bump_q2i40re((void *)&t11, t10);
                }
                {
                    void * t12 = gm_l0;
                    gm_f_parse_prefix_671fi6d((void *)&gm_l6, (void *)NULL, cx, NULL, t12);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
                if (t13) {
                } else {
                    memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                    ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l6) + 8), 96);
                }
                {
                    void * t14 = gm_l0;
                    gm_ts6oqppjh0ba3 t15 = gm_l3;
                    gm_t5si4verbkncp t16 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
                    gm_t5si4verbkncp t17 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l4));
                    gm_f_binary_41fr5r5((void *)&F.l2, (void *)NULL, cx, NULL, t14, t15, &t16, &t17);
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
        gm_t5si4verbkncp t18 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t18);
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
inline __attribute__((aligned(4))) gm_tt7vn9ehj0acr gm_f_mul_op_ab6loj8(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mul_op_ab6loj8 F;
    gm_t3fcbuehh3bs2 gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tt7vn9ehj0acr gm_l1;
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)8ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)2ULL));
            if (!t13) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t14;
            GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)0ULL));
            gm_ts6oqppjh0ba3 t15;
            GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)2ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15 + 1), t14);
            gm_tt7vn9ehj0acr t16;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t16), t15);
            ((uint8_t *)&t16)[2] = 1;
            gm_l1 = t16;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)8ULL));
            if (!t18) {
                goto gm_lb3;
            }
            uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)12ULL));
            if (!t20) {
                goto gm_lb3;
            }
            gm_t9qkh0rsooc8d t21;
            GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)1ULL));
            gm_ts6oqppjh0ba3 t22;
            GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)2ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t22 + 1), t21);
            gm_tt7vn9ehj0acr t23;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t23), t22);
            ((uint8_t *)&t23)[2] = 1;
            gm_l1 = t23;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)8ULL));
            if (!t25) {
                goto gm_lb4;
            }
            uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)16ULL));
            if (!t27) {
                goto gm_lb4;
            }
            gm_t9qkh0rsooc8d t28;
            GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)2ULL));
            gm_ts6oqppjh0ba3 t29;
            GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)2ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t29 + 1), t28);
            gm_tt7vn9ehj0acr t30;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t30), t29);
            ((uint8_t *)&t30)[2] = 1;
            gm_l1 = t30;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)8ULL));
            if (!t32) {
                goto gm_lb5;
            }
            uint8_t t33 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)20ULL));
            if (!t34) {
                goto gm_lb5;
            }
            gm_t9qkh0rsooc8d t35;
            GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)3ULL));
            gm_ts6oqppjh0ba3 t36;
            GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)2ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t36 + 1), t35);
            gm_tt7vn9ehj0acr t37;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t37), t36);
            ((uint8_t *)&t37)[2] = 1;
            gm_l1 = t37;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)8ULL));
            if (!t39) {
                goto gm_lb6;
            }
            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)3ULL));
            if (!t41) {
                goto gm_lb6;
            }
            gm_ts6oqppjh0ba3 t42;
            GM_ST(uint8_t, (uint8_t *)&t42 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)4ULL));
            gm_tt7vn9ehj0acr t43;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t43), t42);
            ((uint8_t *)&t43)[2] = 1;
            gm_l1 = t43;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)8ULL));
            if (!t45) {
                goto gm_lb7;
            }
            uint8_t t46 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t47 = (uint8_t)(t46 == ((uint8_t)4ULL));
            if (!t47) {
                goto gm_lb7;
            }
            gm_ts6oqppjh0ba3 t48;
            GM_ST(uint8_t, (uint8_t *)&t48 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)5ULL));
            gm_tt7vn9ehj0acr t49;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t49), t48);
            ((uint8_t *)&t49)[2] = 1;
            gm_l1 = t49;
            goto gm_lb1;
        }
gm_lb7:;
        {
            gm_tt7vn9ehj0acr t50;
            memset(&t50, 0, sizeof t50);
            gm_l1 = t50;
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 73, 52);
    }
gm_lb1:;
    gm_tt7vn9ehj0acr t51 = gm_l1;
    F.ret = t51;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tt7vn9ehj0acr gm_f_mul_op_ab6loj8_c(gm_t3fcbuehh3bs2 a0) { return gm_f_mul_op_ab6loj8(&a0); }
inline __attribute__((aligned(4))) gm_b16_8 gm_f_op_text_3o86dat(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_op_text_3o86dat F;
    gm_t3fcbuehh3bs2 gm_l0; /* k */
    gm_t9qkh0rsooc8d gm_l1; /* x */
    gm_t9qkh0rsooc8d gm_l2; /* kw */
    GM_STACK_CHECK_SHALLOW(&F, 154u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 gm_l3;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)8ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t8 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)a0) + 8));
            gm_l1 = t8;
            gm_t9qkh0rsooc8d t9 = gm_l1;
            gm_b16_8 t10 = gm_f_punct_text_ov4r40u(t9);
            gm_l3 = t10;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)2ULL));
            if (!t12) {
                goto gm_lb3;
            }
            gm_t9qkh0rsooc8d t13 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)a0) + 8));
            gm_l2 = t13;
            gm_t9qkh0rsooc8d t14 = gm_l2;
            gm_b16_8 t15 = gm_f_keyword_text_149oqn4(t14);
            gm_l3 = t15;
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_b16_8 t16;
            GM_ST(void *, (uint8_t *)&t16, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(0));
            gm_l3 = t16;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 186, 49);
    }
gm_lb1:;
    gm_b16_8 t17 = gm_l3;
    F.ret = t17;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_op_text_3o86dat_c(gm_t3fcbuehh3bs2 a0) { return gm_f_op_text_3o86dat(&a0); }
inline __attribute__((aligned(4))) void gm_f_parens_0pje0fd(void *gm_out, uint32_t a0, uint32_t a1, uint32_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_parens_0pje0fd F;
    uint32_t gm_l0; /* file */
    uint32_t gm_l1; /* lo */
    uint32_t gm_l2; /* hi */
    GM_STACK_CHECK_SHALLOW(&F, 156u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint32_t t4 = gm_l1;
    gm_tl874t2atnlh3 t5;
    GM_ST(uint32_t, ((uint8_t *)&t5 + 0), t2);
    GM_ST(uint32_t, ((uint8_t *)&t5 + 4), t3);
    GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t4);
    gm_b16_8 t6;
    GM_ST(void *, (uint8_t *)&t6, (void *)(gm_smooaouqmm8dj));
    GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(1));
    gm_tbgd14esf0jvi t7;
    GM_ST(uint32_t, (uint8_t *)&t7 + 12, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t7 + 0), t5);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 16), t6);
    uint32_t t8 = gm_l0;
    uint32_t t9 = gm_l2;
    uint32_t t10 = gm_l2;
    gm_tl874t2atnlh3 t11;
    GM_ST(uint32_t, ((uint8_t *)&t11 + 0), t8);
    GM_ST(uint32_t, ((uint8_t *)&t11 + 4), t9);
    GM_ST(uint32_t, ((uint8_t *)&t11 + 8), t10);
    gm_b16_8 t12;
    GM_ST(void *, (uint8_t *)&t12, (void *)(gm_s1asl1e1tvb0k));
    GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(1));
    gm_tbgd14esf0jvi t13;
    GM_ST(uint32_t, (uint8_t *)&t13 + 12, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t13 + 0), t11);
    GM_ST(gm_b16_8, ((uint8_t *)&t13 + 16), t12);
    GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&(*(gm_t0vh9i8m50f41 *)gm_out) + 0), t7);
    GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&(*(gm_t0vh9i8m50f41 *)gm_out) + 32), t13);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_t0vh9i8m50f41 gm_f_parens_0pje0fd_c(uint32_t a0, uint32_t a1, uint32_t a2) { gm_t0vh9i8m50f41 gm_r; gm_f_parens_0pje0fd(&gm_r, a0, a1, a2); return gm_r; }
inline __attribute__((aligned(4))) void gm_f_parse_add_dh9nvbt(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_add_dh9nvbt F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 363u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l2;
    {
        void * t2 = gm_l0;
        gm_f_parse_prefix_671fi6d((void *)&gm_l2, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t3) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l1), (((uint8_t *)&gm_l2) + 8), 96);
    }
    {
        void * t4 = gm_l0;
        gm_t3fcbuehh3bs2 t5;
        gm_f_kind_k239kpg((void *)&t5, t4);
        uint8_t t6 = gm_f_binary_follows_jeb42bi(&t5);
        uint8_t t7 = (uint8_t)!t6;
        if (t7) {
            gm_t5si4verbkncp t8 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l1));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t8);
            goto gm_fdone;
        }
    }
    {
        void * t9 = gm_l0;
        gm_t5si4verbkncp t10 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l1));
        gm_f_add_from_7os0rvi((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t9, &t10);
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
inline __attribute__((aligned(4))) void gm_f_parse_arg_t6fq0nq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_arg_t6fq0nq F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_t08olq97rscn3 gm_l3; /* name */
    GM_STACK_CHECK(&F, 2103u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l6;
    gm_t4jn8fl3lmk5k gm_l7;
    gm_t5asan7c3lidi gm_l8;
    gm_t5asan7c3lidi gm_l9;
    void * t4 = gm_l0;
    uint32_t t5 = gm_f_lo_fp82gt4(t4);
    gm_l1 = t5;
    void * t6 = gm_l0;
    gm_t9qkh0rsooc8d t7;
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)50ULL));
    uint8_t t8 = gm_f_at_54906rm(t6, t7);
    if (t8) {
        {
            void * t9 = gm_l0;
            gm_tm4pc0emhrv1g t10;
            gm_f_bump_q2i40re((void *)&t10, t9);
        }
        {
            void * t11 = gm_l0;
            gm_f_parse_expr_bkb2n6e((void *)&gm_l6, (void *)NULL, cx, NULL, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
        if (t12) {
        } else {
            memset(&(*(gm_t9lpn291mmb20 *)gm_out), 0, sizeof (*(gm_t9lpn291mmb20 *)gm_out));
            ((uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l6) + 8), 96);
        }
        {
            gm_t5si4verbkncp t13 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
            void * t14 = gm_l0;
            uint32_t t15 = gm_l1;
            gm_t7gks08e82ne4 t16;
            memset(&t16, 0, sizeof t16);
            GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)2ULL));
            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&t16 + 8), t13);
            gm_tl874t2atnlh3 t17 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t14, t15));
            gm_tghiimnea794m t18;
            GM_ST(uint32_t, (uint8_t *)&t18 + 148, 0);
            GM_ST(gm_t7gks08e82ne4, ((uint8_t *)&t18 + 0), t16);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t18 + 136), t17);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out))[0] = 0;
            GM_ST(gm_tghiimnea794m, ((uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out) + 8), t18);
            goto gm_fdone;
        }
    }
    {
        {
            void * t19 = gm_l0;
            uint8_t t20 = gm_f_nth_is_name_oqhoobd(t19, ((uint64_t)0ULL));
            if (!t20) {
                goto gm_lb2;
            }
            void * t21 = gm_l0;
            gm_t9qkh0rsooc8d t22;
            GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)56ULL));
            uint8_t t23 = gm_f_nth_is_3fgqmcb(t21, ((uint64_t)1ULL), t22);
            if (!t23) {
                goto gm_lb2;
            }
            {
                void * t24 = gm_l0;
                gm_t3fcbuehh3bs2 t25;
                gm_f_kind_k239kpg((void *)&t25, t24);
                uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&t25) + 0));
                uint8_t t27 = (uint8_t)((t26 == ((uint8_t)1ULL)));
                gm_t3fcbuehh3bs2 t28;
                GM_ST(uint8_t, (uint8_t *)&t28 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t28 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t28 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t28 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&t28 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t28 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)1ULL));
                if (t27) {
                    void * t29 = gm_l0;
                    void * t30 = gm_l0;
                    gm_tl874t2atnlh3 t31 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t30));
                    gm_b16_8 t32;
                    GM_ST(void *, (uint8_t *)&t32, (void *)(gm_s4niue72anpss));
                    GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(36));
                    gm_b0_1 t33 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t29, t31, t32);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            {
                void * t34 = gm_l0;
                gm_b16_8 t35;
                GM_ST(void *, (uint8_t *)&t35, (void *)(gm_s3tpa8q2q7llg));
                GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(16));
                gm_f_parse_name_figjvbe((void *)&gm_l7, (void *)NULL, cx, NULL, t34, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t36 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
            if (t36) {
            } else {
                memset(&(*(gm_t9lpn291mmb20 *)gm_out), 0, sizeof (*(gm_t9lpn291mmb20 *)gm_out));
                ((uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                memmove(((uint8_t *)&gm_l3), (((uint8_t *)&gm_l7) + 8), 32);
            }
            {
                void * t37 = gm_l0;
                gm_tm4pc0emhrv1g t38;
                gm_f_bump_q2i40re((void *)&t38, t37);
            }
            {
                void * t39 = gm_l0;
                gm_f_parse_seq_expr_6up60aa((void *)&gm_l8, (void *)NULL, cx, NULL, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t40 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
            if (t40) {
            } else {
                memset(&(*(gm_t9lpn291mmb20 *)gm_out), 0, sizeof (*(gm_t9lpn291mmb20 *)gm_out));
                ((uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l8) + 8), 96);
            }
            {
                gm_t08olq97rscn3 t41 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l3));
                gm_t5si4verbkncp t42 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l4));
                gm_tjtk8h3nu7tan t43;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t43 + 0), t41);
                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&t43 + 32), t42);
                void * t44 = gm_l0;
                uint32_t t45 = gm_l1;
                gm_t7gks08e82ne4 t46;
                GM_ST(uint8_t, (uint8_t *)&t46 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t46 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t46 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)1ULL));
                GM_ST(gm_tjtk8h3nu7tan, ((uint8_t *)&t46 + 8), t43);
                gm_tl874t2atnlh3 t47 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t44, t45));
                gm_tghiimnea794m t48;
                GM_ST(uint32_t, (uint8_t *)&t48 + 148, 0);
                GM_ST(gm_t7gks08e82ne4, ((uint8_t *)&t48 + 0), t46);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t48 + 136), t47);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out))[0] = 0;
                GM_ST(gm_tghiimnea794m, ((uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out) + 8), t48);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t49 = gm_l0;
        gm_f_parse_seq_expr_6up60aa((void *)&gm_l9, (void *)NULL, cx, NULL, t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t50 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t50) {
    } else {
        memset(&(*(gm_t9lpn291mmb20 *)gm_out), 0, sizeof (*(gm_t9lpn291mmb20 *)gm_out));
        ((uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l9) + 8), 96);
    }
    {
        gm_t5si4verbkncp t51 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l5));
        void * t52 = gm_l0;
        uint32_t t53 = gm_l1;
        gm_t7gks08e82ne4 t54;
        memset(&t54, 0, sizeof t54);
        GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&t54 + 8), t51);
        gm_tl874t2atnlh3 t55 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t52, t53));
        gm_tghiimnea794m t56;
        GM_ST(uint32_t, (uint8_t *)&t56 + 148, 0);
        GM_ST(gm_t7gks08e82ne4, ((uint8_t *)&t56 + 0), t54);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t56 + 136), t55);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out))[0] = 0;
        GM_ST(gm_tghiimnea794m, ((uint8_t *)&(*(gm_t9lpn291mmb20 *)gm_out) + 8), t56);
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
inline __attribute__((aligned(4))) void gm_f_parse_bang_irmkots(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_parse_bang_irmkots F;
    uint32_t gm_l2; /* start */
    GM_STACK_CHECK(&F, 612u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    uint32_t t6 = GM_LD(uint32_t, ((((uint8_t *)&F.l1) + 80) + 4));
    gm_l2 = t6;
    {
        {
            {
                void * t7 = F.l0;
                gm_t3fcbuehh3bs2 t8;
                gm_f_nth_c0r2nvs((void *)&t8, t7, ((uint64_t)1ULL));
                uint8_t t9 = gm_f_can_begin_type_a3rjrm7(&t8);
                if (!t9) {
                    goto gm_lb2;
                }
            }
            void * t10 = F.l0;
            uint8_t t11 = gm_f_declaration_at_fkr3fjr(t10, ((uint64_t)1ULL));
            uint8_t t12 = (uint8_t)!t11;
            if (!t12) {
                goto gm_lb2;
            }
            {
                void * t13 = F.l0;
                gm_closure t14 = ((gm_closure){(void *)gm_f_fn_kt31cil, (void *)&F.h, cx});
                gm_f_speculate_djd8kc6((void *)&F.l3, (void *)NULL, cx, NULL, t13, t14);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t15 = (uint8_t)((((uint8_t *)&F.l3))[96] != 0);
                    if (!t15) {
                        goto gm_lb4;
                    }
                    {
                        memmove(((uint8_t *)&F.l4), ((uint8_t *)&F.l3), 96);
                    }
                    void * t16 = F.l0;
                    void * t17 = (void *)((uint8_t *)&F.l1);
                    void * t18 = (void *)((uint8_t *)&F.l4);
                    gm_b0_1 t19 = gm_f_check_optional_error_84lvj6v((void *)NULL, cx, NULL, t16, t17, t18);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t20 = F.l0;
                        void * t21 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l1)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t22 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l4)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t3mf58gv9kf3n t23;
                        GM_ST(void *, ((uint8_t *)&t23 + 0), t21);
                        GM_ST(void *, ((uint8_t *)&t23 + 8), t22);
                        void * t24 = F.l0;
                        uint32_t t25 = gm_l2;
                        gm_tgred596vnmpr t26;
                        memset(&t26, 0, sizeof t26);
                        GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)16ULL));
                        GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t26 + 8), t23);
                        gm_tl874t2atnlh3 t27 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t24, t25));
                        gm_t5si4verbkncp t28;
                        gm_f_mk_expr_53qj7nd((void *)&t28, t20, &t26, GM_CONV(gm_cseahvg8v7p0vs, t27));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t28);
                        goto gm_fdone;
                    }
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t29 = F.l0;
        gm_tm4pc0emhrv1g t30;
        gm_f_bump_q2i40re((void *)&t30, t29);
    }
    {
        void * t31 = F.l0;
        void * t32 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t33 = F.l0;
        uint32_t t34 = gm_l2;
        gm_tgred596vnmpr t35;
        memset(&t35, 0, sizeof t35);
        GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)15ULL));
        GM_ST(void *, ((uint8_t *)&t35 + 8), t32);
        gm_tl874t2atnlh3 t36 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t33, t34));
        gm_t5si4verbkncp t37;
        gm_f_mk_expr_53qj7nd((void *)&t37, t31, &t35, GM_CONV(gm_cseahvg8v7p0vs, t36));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t37);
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
inline __attribute__((aligned(4))) void gm_f_parse_bit_h83vs72(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_bit_h83vs72 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 363u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l2;
    {
        void * t2 = gm_l0;
        gm_f_parse_prefix_671fi6d((void *)&gm_l2, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t3) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l1), (((uint8_t *)&gm_l2) + 8), 96);
    }
    {
        void * t4 = gm_l0;
        gm_t3fcbuehh3bs2 t5;
        gm_f_kind_k239kpg((void *)&t5, t4);
        uint8_t t6 = gm_f_binary_follows_jeb42bi(&t5);
        uint8_t t7 = (uint8_t)!t6;
        if (t7) {
            gm_t5si4verbkncp t8 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l1));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t8);
            goto gm_fdone;
        }
    }
    {
        void * t9 = gm_l0;
        gm_t5si4verbkncp t10 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l1));
        gm_f_bit_from_pu2bq19((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t9, &t10);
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
inline __attribute__((aligned(4))) void gm_f_parse_block_expr_0j6b78q(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_block_expr_0j6b78q F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 320u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l2;
    gm_toc4mrkn2e7o9 gm_l3;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_saojtqmfeak72));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_t9qkh0rsooc8d t4 = gm_f_deny_in_head_06d9o22((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t5) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t6 = gm_l0;
        gm_f_parse_block_tpg3f1i((void *)&gm_l3, (void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t7) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l1), (((uint8_t *)&gm_l3) + 8), 40);
    }
    {
        void * t8 = gm_l0;
        gm_t79rbdv4rafe5 t9 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l1));
        gm_tl874t2atnlh3 t10 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 24));
        gm_tgred596vnmpr t11;
        GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t11 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t11 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t11 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t11 + 56, 0);
        GM_ST(uint64_t, (uint8_t *)&t11 + 64, 0);
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)43ULL));
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t11 + 8), t9);
        gm_t5si4verbkncp t12;
        gm_f_mk_expr_53qj7nd((void *)&t12, t8, &t11, GM_CONV(gm_cseahvg8v7p0vs, t10));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t12);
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
inline __attribute__((aligned(4))) void gm_f_parse_break_hehputf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_break_hehputf F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_b16_8 gm_l3; /* sym */
    void * gm_l4; /* value */
    GM_STACK_CHECK(&F, 764u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    gm_t3fcbuehh3bs2 gm_l6;
    gm_t5asan7c3lidi gm_l7;
    void * t7 = gm_l0;
    uint32_t t8 = gm_f_lo_fp82gt4(t7);
    gm_l1 = t8;
    {
        void * t9 = gm_l0;
        gm_tm4pc0emhrv1g t10;
        gm_f_bump_q2i40re((void *)&t10, t9);
    }
    {
        void * t11 = gm_l0;
        gm_f_eat_label_7eokqmm((void *)&F.l2, t11);
    }
    {
        {
            uint8_t t12 = (uint8_t)((((uint8_t *)&F.l2))[32] != 0);
            if (t12) {
                goto gm_lb2;
            }
            gm_l5 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l5 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 740, 8);
    }
gm_lb1:;
    uint8_t t13 = gm_l5;
    if (t13) {
        {
            {
                {
                    void * t14 = gm_l0;
                    gm_f_kind_k239kpg((void *)&gm_l6, t14);
                }
                uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                uint8_t t16 = (uint8_t)(t15 == ((uint8_t)0ULL));
                if (!t16) {
                    goto gm_lb5;
                }
                gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l6) + 8));
                gm_l3 = t17;
                {
                    void * t18 = gm_l0;
                    gm_t3fcbuehh3bs2 t19;
                    gm_f_nth_c0r2nvs((void *)&t19, t18, ((uint64_t)1ULL));
                    uint8_t t20 = gm_f_ends_expr_after_name_5t7p9lg(&t19);
                    if (t20) {
                        void * t21 = gm_l0;
                        void * t22 = gm_l0;
                        gm_tl874t2atnlh3 t23 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t22));
                        gm_b16_8 t24 = gm_l3;
                        gm_tnpifv20irnph t25;
                        GM_ST(gm_b16_8, ((uint8_t *)&t25 + 0), t24);
                        gm_b16_8 t26 = gm_f_format_pb6f6q3((void *)NULL, cx, NULL, t25);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&t26));
                        gm_b0_1 t28 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t21, t23, t27);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                }
                goto gm_lb4;
            }
gm_lb5:;
        }
gm_lb4:;
    }
    gm_l4 = ((void *)0);
    {
        void * t29 = gm_l0;
        gm_t3fcbuehh3bs2 t30;
        gm_f_kind_k239kpg((void *)&t30, t29);
        uint8_t t31 = gm_f_can_begin_expr_rmia9bs(&t30);
        if (t31) {
            {
                void * t32 = gm_l0;
                gm_f_parse_operand_o8cn39s((void *)&gm_l7, (void *)NULL, cx, NULL, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t33 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
            if (t33) {
            } else {
                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                void * t34 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l7) + 8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l4 = t34;
            }
        }
    }
    {
        void * t35 = gm_l0;
        void * t36 = gm_l4;
        gm_t1s75i08qtptd t37 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l2));
        gm_tchr52g0ema53 t38;
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t38 + 0), t37);
        GM_ST(void *, ((uint8_t *)&t38 + 40), t36);
        void * t39 = gm_l0;
        uint32_t t40 = gm_l1;
        gm_tgred596vnmpr t41;
        GM_ST(uint8_t, (uint8_t *)&t41 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t41 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t41 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t41 + 56, 0);
        GM_ST(uint64_t, (uint8_t *)&t41 + 64, 0);
        GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)45ULL));
        GM_ST(gm_tchr52g0ema53, ((uint8_t *)&t41 + 8), t38);
        gm_tl874t2atnlh3 t42 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t39, t40));
        gm_t5si4verbkncp t43;
        gm_f_mk_expr_53qj7nd((void *)&t43, t35, &t41, GM_CONV(gm_cseahvg8v7p0vs, t42));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t43);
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
inline __attribute__((aligned(4))) void gm_f_parse_call_args_32e205h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_call_args_32e205h F;
    void * gm_l0; /* p */
    gm_toh0ootodhjue gm_l1; /* old */
    uint8_t gm_l3; /* trailing */
    GM_STACK_CHECK(&F, 468u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t0u0j6voh3loe gm_l4;
    gm_t9lpn291mmb20 gm_l5;
    gm_t0u0j6voh3loe gm_l6;
    {
        void * t7 = gm_l0;
        gm_b16_8 t8;
        GM_ST(void *, (uint8_t *)&t8, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(0));
        gm_t9qkh0rsooc8d t9;
        GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)62ULL));
        gm_t0u0j6voh3loe t10 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t7, t9, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t10;
        uint8_t t11 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
        if (t11) {
        } else {
            GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 24, 0);
            ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_tl874t2atnlh3 t12 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l4) + 4));
        void * t13 = gm_l0;
        gm_toh0ootodhjue t14;
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t14 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t14 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t15 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t13, GM_CONV(gm_cs3cuou245tr5f, t14)));
        gm_l1 = t15;
        {
            gm_trqfvmjtt4sij t16;
            gm_f_list_6oos54v((void *)&t16, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_ld6_1;
            }
            F.l2 = t16;
        }
        gm_l3 = ((uint8_t)0);
        {
            for (;;) {
                void * t17 = gm_l0;
                gm_t9qkh0rsooc8d t18;
                GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)63ULL));
                uint8_t t19 = gm_f_at_54906rm(t17, t18);
                uint8_t t20 = (uint8_t)!t19;
                if (!t20) {
                    goto gm_lb2;
                }
                {
                    {
                        void * t21 = (void *)((uint8_t *)&F.l2);
                        void * t22 = gm_l0;
                        gm_f_parse_arg_t6fq0nq((void *)&gm_l5, (void *)NULL, cx, NULL, t22);
                        if (gm_unw.kind) {
                            goto gm_ld6_1;
                        }
                        uint8_t t23 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                        if (t23) {
                        } else {
                            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.ret + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.ret + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.ret + 24, 0);
                            ((uint8_t *)&F.ret)[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld6_1;
                        }
                        gm_b0_1 t24 = gm_f_push_jis5lhu((void *)NULL, cx, NULL, t21, &(*(gm_tghiimnea794m *)(((uint8_t *)&gm_l5) + 8)));
                        if (gm_unw.kind) {
                            goto gm_ld6_1;
                        }
                    }
                    gm_l3 = ((uint8_t)0);
                    void * t25 = gm_l0;
                    gm_t9qkh0rsooc8d t26;
                    GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)57ULL));
                    uint8_t t27 = gm_f_eat_qmock9g(t25, t26);
                    uint8_t t28 = (uint8_t)!t27;
                    if (t28) {
                        goto gm_lb2;
                    }
                    gm_l3 = ((uint8_t)1);
                }
gm_lb4:;
            }
        }
gm_lb2:;
        void * t29 = gm_l0;
        gm_b16_8 t30;
        GM_ST(void *, (uint8_t *)&t30, (void *)(gm_s5us2hgd173vu));
        GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(26));
        gm_t9qkh0rsooc8d t31;
        GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)63ULL));
        gm_t0u0j6voh3loe t32 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t29, t31, t30);
        if (gm_unw.kind) {
            goto gm_ld6_1;
        }
        gm_l6 = t32;
        uint8_t t33 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
        if (t33) {
        } else {
            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&F.ret + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&F.ret + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&F.ret + 24, 0);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld6_1;
        }
        gm_tl874t2atnlh3 t34 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l6) + 4));
        {
            gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
            uint8_t t36 = gm_l3;
            gm_th2lqbo77pvsc t37;
            GM_ST(uint8_t, (uint8_t *)&t37 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&t37 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&t37 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t37 + 0), t35);
            GM_ST(uint8_t, ((uint8_t *)&t37 + 16), t36);
            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
            ((uint8_t *)&F.ret)[0] = 0;
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.ret + 8), t37);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld6_1;
        }
    }
    {
        void * t38 = gm_l0;
        gm_toh0ootodhjue t39 = gm_l1;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t38) + 128), t39);
    }
    goto gm_ls40;
gm_ld6_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t41 = gm_l0;
        gm_toh0ootodhjue t42 = gm_l1;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t41) + 128), t42);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls40:;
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
inline __attribute__((aligned(4))) void gm_f_parse_case_block_qu5q0eo(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_ts6oqppjh0ba3 a2) {
    struct gm_fr_parse_case_block_qu5q0eo F;
    void * gm_l0; /* p */
    gm_ts6oqppjh0ba3 gm_l2; /* op */
    uint32_t gm_l3; /* start */
    gm_b16_8 gm_l4; /* arms */
    gm_tl874t2atnlh3 gm_l5; /* whole */
    gm_t08olq97rscn3 gm_l6; /* name */
    void * gm_l7; /* scrutinee */
    GM_STACK_CHECK(&F, 1085u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t9qkh0rsooc8d gm_l9;
    gm_b16_8 gm_l10;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l3 = t3;
    {
        void * t4 = gm_l0;
        gm_tm4pc0emhrv1g t5;
        gm_f_bump_q2i40re((void *)&t5, t4);
    }
    void * t6 = gm_l0;
    gm_t9qkh0rsooc8d t7 = gm_f_enter_5bf793b((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t7;
    uint8_t t8 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t8) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t9 = gm_l0;
    gm_b16_8 t10 = gm_f_parse_arms_24fl9da((void *)NULL, cx, NULL, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t10;
    void * t11 = gm_l0;
    gm_f_leave_rb20u32(t11);
    void * t12 = gm_l0;
    uint32_t t13 = gm_l3;
    gm_tl874t2atnlh3 t14 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t12, t13));
    gm_l5 = t14;
    gm_ts6oqppjh0ba3 t15 = gm_l2;
    uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&t15) + 0));
    uint8_t t17 = (uint8_t)((t16 == ((uint8_t)21ULL)));
    gm_ts6oqppjh0ba3 t18;
    GM_ST(uint8_t, (uint8_t *)&t18 + 1, 0);
    GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)21ULL));
    if (t17) {
        gm_b16_8 t19;
        GM_ST(void *, (uint8_t *)&t19, (void *)(gm_spi47lg4tr80j));
        GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(2));
        gm_l10 = t19;
    } else {
        gm_b16_8 t20;
        GM_ST(void *, (uint8_t *)&t20, (void *)(gm_s920dpvvv6cej));
        GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(3));
        gm_l10 = t20;
    }
    {
        gm_b16_8 t21 = gm_l10;
        gm_tl874t2atnlh3 t22 = gm_l5;
        gm_tl874t2atnlh3 t23 = GM_CONV(gm_tl874t2atnlh3, gm_f_shrink_to_lo_iok07dh(GM_CONV(gm_cseahvg8v7p0vs, t22)));
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 28, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l6 + 0), t21);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&gm_l6 + 16), t23);
    }
    {
        void * t24 = gm_l0;
        gm_t08olq97rscn3 t25 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l6));
        gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l6) + 16));
        gm_tgred596vnmpr t27;
        memset(&t27, 0, sizeof t27);
        GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)6ULL));
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t27 + 8), t25);
        gm_t5si4verbkncp t28;
        gm_f_mk_expr_53qj7nd((void *)&t28, t24, &t27, GM_CONV(gm_cseahvg8v7p0vs, t26));
        void * t29 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t29;
    }
    {
        void * t30 = gm_l0;
        void * t31 = gm_l7;
        gm_b16_8 t32 = gm_l4;
        gm_tl874t2atnlh3 t33 = gm_l5;
        gm_tiacef8jroje2 t34;
        GM_ST(uint32_t, (uint8_t *)&t34 + 36, 0);
        GM_ST(void *, ((uint8_t *)&t34 + 0), t31);
        GM_ST(gm_b16_8, ((uint8_t *)&t34 + 8), t32);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t34 + 24), t33);
        void * t35 = gm_f_new_lrokjci((void *)NULL, cx, NULL, &t34, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ko78ppb6kp1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t36 = gm_l5;
        gm_tgred596vnmpr t37;
        memset(&t37, 0, sizeof t37);
        GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)40ULL));
        GM_ST(void *, ((uint8_t *)&t37 + 8), t35);
        gm_f_mk_expr_53qj7nd((void *)&F.l8, t30, &t37, GM_CONV(gm_cseahvg8v7p0vs, t36));
    }
    {
        void * t38 = gm_l0;
        void * t39 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t08olq97rscn3 t40 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l6));
        gm_t1s75i08qtptd t41;
        GM_ST(uint8_t, (uint8_t *)&t41 + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&t41 + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&t41 + 36, 0);
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t41), t40);
        ((uint8_t *)&t41)[32] = 1;
        void * t42 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ts6oqppjh0ba3 t43 = gm_l2;
        uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&t43) + 0));
        uint8_t t45 = (uint8_t)((t44 == ((uint8_t)20ULL)));
        gm_tjmgfr376jbv2 t46;
        GM_ST(uint8_t, (uint8_t *)&t46 + 57, 0);
        GM_ST(uint16_t, (uint8_t *)&t46 + 58, 0);
        GM_ST(uint32_t, (uint8_t *)&t46 + 60, 0);
        GM_ST(void *, ((uint8_t *)&t46 + 0), t39);
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t46 + 8), t41);
        GM_ST(void *, ((uint8_t *)&t46 + 48), t42);
        GM_ST(uint8_t, ((uint8_t *)&t46 + 56), t45);
        gm_tl874t2atnlh3 t47 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 80));
        gm_tl874t2atnlh3 t48 = gm_l5;
        gm_ts6oqppjh0ba3 t49;
        GM_ST(uint8_t, (uint8_t *)&t49 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)20ULL));
        gm_tgred596vnmpr t50;
        GM_ST(uint8_t, (uint8_t *)&t50 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t50 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t50 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)14ULL));
        GM_ST(gm_tjmgfr376jbv2, ((uint8_t *)&t50 + 8), t46);
        gm_tl874t2atnlh3 t51 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t47), GM_CONV(gm_cseahvg8v7p0vs, t48)));
        gm_t5si4verbkncp t52;
        gm_f_mk_expr_53qj7nd((void *)&t52, t38, &t50, GM_CONV(gm_cseahvg8v7p0vs, t51));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t52);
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
__attribute__((aligned(4))) void gm_f_parse_cmp_q5clpig(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_cmp_q5clpig F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* start_pos */
    gm_ts6oqppjh0ba3 gm_l4; /* op */
    uint8_t gm_l5; /* first_rel */
    gm_tl874t2atnlh3 gm_l8; /* at */
    uint8_t gm_l10; /* negated */
    gm_th2lqbo77pvsc gm_l11; /* fix */
    gm_t08olq97rscn3 gm_l12; /* mid */
    int32_t gm_l13; /* count */
    gm_b16_8 gm_l14; /* text */
    GM_STACK_CHECK(&F, 2224u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l15;
    gm_t5asan7c3lidi gm_l16;
    gm_tt7vn9ehj0acr gm_l17;
    gm_t5asan7c3lidi gm_l18;
    uint8_t gm_l19;
    gm_tt7vn9ehj0acr gm_l20;
    uint8_t gm_l21;
    uint8_t gm_l22;
    gm_tt7vn9ehj0acr gm_l23;
    gm_t5asan7c3lidi gm_l24;
    void * t17 = gm_l0;
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)t17) + 72));
    gm_l1 = t18;
    {
        void * t19 = gm_l0;
        gm_f_parse_prefix_671fi6d((void *)&gm_l15, (void *)NULL, cx, NULL, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t20 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
    if (t20) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l15) + 8), 96);
    }
    {
        void * t21 = gm_l0;
        gm_t3fcbuehh3bs2 t22;
        gm_f_kind_k239kpg((void *)&t22, t21);
        uint8_t t23 = gm_f_binary_follows_jeb42bi(&t22);
        uint8_t t24 = (uint8_t)!t23;
        if (t24) {
            gm_t5si4verbkncp t25 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t25);
            goto gm_fdone;
        }
    }
    {
        void * t26 = gm_l0;
        gm_t5si4verbkncp t27 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
        gm_f_range_from_5v6ko9m((void *)&gm_l16, (void *)NULL, cx, NULL, t26, &t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t28 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
    if (t28) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l16) + 8), 96);
    }
    {
        void * t29 = gm_l0;
        gm_t3fcbuehh3bs2 t30;
        gm_f_kind_k239kpg((void *)&t30, t29);
        gm_tt7vn9ehj0acr t31 = gm_f_cmp_op_9gj7im4(&t30);
        gm_l17 = t31;
    }
    uint8_t t32 = (uint8_t)((((uint8_t *)&gm_l17))[2] != 0);
    if (t32) {
        gm_ts6oqppjh0ba3 t33 = GM_LD(gm_ts6oqppjh0ba3, ((uint8_t *)&gm_l17));
        gm_l4 = t33;
    } else {
        gm_t5si4verbkncp t34 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t34);
        goto gm_fdone;
    }
    {
        void * t35 = gm_l0;
        gm_t3fcbuehh3bs2 t36;
        gm_f_kind_k239kpg((void *)&t36, t35);
        uint8_t t37 = gm_f_is_relational_n3goics(&t36);
        gm_l5 = t37;
    }
    {
        void * t38 = gm_l0;
        gm_tm4pc0emhrv1g t39;
        gm_f_bump_q2i40re((void *)&t39, t38);
    }
    {
        void * t40 = gm_l0;
        gm_f_parse_range_o9o2al7((void *)&gm_l18, (void *)NULL, cx, NULL, t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t41 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
    if (t41) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l18) + 8), 96);
    }
    {
        void * t42 = gm_l0;
        gm_ts6oqppjh0ba3 t43 = gm_l4;
        gm_t5si4verbkncp t44 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l3));
        gm_t5si4verbkncp t45 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l6));
        gm_f_binary_41fr5r5((void *)&F.l7, (void *)NULL, cx, NULL, t42, t43, &t44, &t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t46 = gm_l0;
        gm_t3fcbuehh3bs2 t47;
        gm_f_kind_k239kpg((void *)&t47, t46);
        gm_tt7vn9ehj0acr t48 = gm_f_cmp_op_9gj7im4(&t47);
        gm_l20 = t48;
    }
    {
        {
            uint8_t t49 = (uint8_t)((((uint8_t *)&gm_l20))[2] != 0);
            if (t49) {
                goto gm_lb2;
            }
            gm_l19 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l19 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 159, 8);
    }
gm_lb1:;
    uint8_t t50 = gm_l19;
    if (t50) {
        gm_t5si4verbkncp t51 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l7));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t51);
        goto gm_fdone;
    }
    void * t52 = gm_l0;
    gm_tl874t2atnlh3 t53 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t52));
    gm_l8 = t53;
    {
        gm_tl874t2atnlh3 t54 = gm_l8;
        gm_b16_8 t55;
        GM_ST(void *, (uint8_t *)&t55, (void *)(gm_s5lrfo6g7933d));
        GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(49));
        gm_t4gut2c9fj1kt t56;
        gm_f_error_s6hn871((void *)&t56, (void *)NULL, cx, NULL, t54, t55);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t56;
    }
    uint64_t t57 = gm_l1;
    uint8_t t58 = (t57 > ((uint64_t)0ULL));
    if (t58) {
        void * t59 = gm_l0;
        void * t60 = GM_LD(void *, (((uint8_t *)t59) + 8));
        uint64_t t61 = GM_LD(uint64_t, ((((uint8_t *)t59) + 8) + 8));
        uint64_t t62 = gm_l1;
        uint64_t r63; bool o64 = __builtin_sub_overflow(t62, ((uint64_t)1ULL), &r63);
        if (o64) gm_trap("integer overflow in `-`", gm_src0dtioet3p4f6, 165, 41);
        uint64_t t65 = r63;
        if ((uintptr_t)t65 >= (uintptr_t)(t61)) gm_trap_index((uintptr_t)t65, t61, gm_src0dtioet3p4f6, 165, 34);
        gm_t9qkh0rsooc8d t66;
        GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)18ULL));
        uint8_t t67 = GM_LD(uint8_t, ((((uint8_t *)t60) + (uintptr_t)t65 * 48) + 0));
        uint8_t t68 = (uint8_t)(t67 == ((uint8_t)2ULL));
        if (t68) {
            gm_t9qkh0rsooc8d t69 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t60) + (uintptr_t)t65 * 48) + 8));
            t68 = (uint8_t)gm_eq2ceic3f8rp(((uint8_t *)&t69), ((uint8_t *)&t66));
        }
        uint8_t t70 = (uint8_t)(t68);
        gm_t3fcbuehh3bs2 t71 = GM_LD(gm_t3fcbuehh3bs2, (((uint8_t *)t60) + (uintptr_t)t65 * 48));
        gm_t3fcbuehh3bs2 t72;
        GM_ST(uint8_t, (uint8_t *)&t72 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t72 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t72 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t72 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t72 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t72 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t72 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t72 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t72 + 8), t66);
        gm_l21 = t70;
    } else {
        gm_l21 = ((uint8_t)0);
    }
    uint8_t t73 = gm_l21;
    gm_l10 = t73;
    {
        memset(&gm_l11, 0, sizeof gm_l11);
    }
    {
        {
            uint8_t t74 = GM_LD(uint8_t, ((((uint8_t *)&F.l6) + 8) + 0));
            uint8_t t75 = (uint8_t)(t74 == ((uint8_t)6ULL));
            if (!t75) {
                goto gm_lb5;
            }
            memmove(((uint8_t *)&gm_l12), ((((uint8_t *)&F.l6) + 8) + 8), 32);
            {
                {
                    uint8_t t76 = gm_l5;
                    if (!t76) {
                        goto gm_lb7;
                    }
                    {
                        void * t77 = gm_l0;
                        gm_t3fcbuehh3bs2 t78;
                        gm_f_kind_k239kpg((void *)&t78, t77);
                        uint8_t t79 = gm_f_is_relational_n3goics(&t78);
                        if (!t79) {
                            goto gm_lb7;
                        }
                    }
                    uint8_t t80 = gm_l10;
                    uint8_t t81 = (uint8_t)!t80;
                    if (!t81) {
                        goto gm_lb7;
                    }
                    {
                        gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                        void * t83 = gm_l0;
                        gm_t3fcbuehh3bs2 t84;
                        gm_f_kind_k239kpg((void *)&t84, t83);
                        gm_b16_8 t85 = gm_f_op_text_3o86dat(&t84);
                        gm_t6j6smj7qoctu t86;
                        GM_ST(gm_b16_8, ((uint8_t *)&t86 + 0), t82);
                        GM_ST(gm_b16_8, ((uint8_t *)&t86 + 16), t85);
                        gm_b16_8 t87 = gm_f_format_5k9iv40((void *)NULL, cx, NULL, &t86);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&t87));
                        GM_ST(uint8_t, (uint8_t *)&gm_l11 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l11 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l11 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l11), t88);
                        ((uint8_t *)&gm_l11)[16] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb7:;
            }
gm_lb6:;
            goto gm_lb4;
        }
gm_lb5:;
    }
gm_lb4:;
    gm_l13 = ((int32_t)0LL);
    {
        for (;;) {
            void * t89 = gm_l0;
            gm_t3fcbuehh3bs2 t90;
            gm_f_kind_k239kpg((void *)&t90, t89);
            gm_tt7vn9ehj0acr t91 = gm_f_cmp_op_9gj7im4(&t90);
            gm_l23 = t91;
            {
                {
                    uint8_t t92 = (uint8_t)((((uint8_t *)&gm_l23))[2] != 0);
                    if (t92) {
                        goto gm_lb12;
                    }
                    gm_l22 = ((uint8_t)0);
                    goto gm_lb11;
                }
gm_lb12:;
                {
                    gm_l22 = ((uint8_t)1);
                    goto gm_lb11;
                }
gm_lb13:;
                gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 173, 11);
            }
gm_lb11:;
            uint8_t t93 = gm_l22;
            if (!t93) {
                goto gm_lb8;
            }
            {
                {
                    void * t94 = gm_l0;
                    gm_tm4pc0emhrv1g t95;
                    gm_f_bump_q2i40re((void *)&t95, t94);
                }
                {
                    void * t96 = gm_l0;
                    gm_f_parse_range_o9o2al7((void *)&gm_l24, (void *)NULL, cx, NULL, t96);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t97 = (uint8_t)!((((uint8_t *)&gm_l24))[0] != 0);
                if (t97) {
                } else {
                    memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                    ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                }
                int32_t t98 = gm_l13;
                int32_t r99; bool o100 = __builtin_add_overflow(t98, ((int32_t)1LL), &r99);
                if (o100) gm_trap("integer overflow in `+`", gm_src0dtioet3p4f6, 176, 9);
                int32_t t101 = r99;
                gm_l13 = t101;
            }
gm_lb10:;
        }
    }
gm_lb8:;
    {
        {
            uint8_t t102 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
            if (!t102) {
                goto gm_lb15;
            }
            gm_b16_8 t103 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l11));
            gm_l14 = t103;
            int32_t t104 = gm_l13;
            uint8_t t105 = ((t104 == ((int32_t)1LL)));
            if (t105) {
                void * t106 = (void *)((uint8_t *)&F.l9);
                gm_b16_8 t107;
                GM_ST(void *, (uint8_t *)&t107, (void *)(gm_s27pt4vcvtscl));
                GM_ST(uintptr_t, (uint8_t *)&t107 + 8, (uintptr_t)(23));
                gm_tl874t2atnlh3 t108 = gm_l8;
                gm_b16_8 t109 = gm_l14;
                gm_b0_1 t110 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t106, t107, t108, t109);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb14;
        }
gm_lb15:;
    }
gm_lb14:;
    {
        void * t111 = gm_l0;
        gm_b0_1 t112 = gm_f_report_diag_big1nsf((void *)NULL, cx, NULL, t111, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l9)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_t5si4verbkncp t113 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l7));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t113);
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
inline __attribute__((aligned(4))) void gm_f_parse_continue_ertnf67(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_continue_ertnf67 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_b16_8 gm_l3; /* sym */
    GM_STACK_CHECK(&F, 497u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l4;
    gm_t3fcbuehh3bs2 gm_l5;
    void * t7 = gm_l0;
    uint32_t t8 = gm_f_lo_fp82gt4(t7);
    gm_l1 = t8;
    {
        void * t9 = gm_l0;
        gm_tm4pc0emhrv1g t10;
        gm_f_bump_q2i40re((void *)&t10, t9);
    }
    {
        void * t11 = gm_l0;
        gm_f_eat_label_7eokqmm((void *)&F.l2, t11);
    }
    {
        {
            uint8_t t12 = (uint8_t)((((uint8_t *)&F.l2))[32] != 0);
            if (t12) {
                goto gm_lb2;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l4 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 763, 8);
    }
gm_lb1:;
    uint8_t t13 = gm_l4;
    if (t13) {
        {
            {
                {
                    void * t14 = gm_l0;
                    gm_f_kind_k239kpg((void *)&gm_l5, t14);
                }
                uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                uint8_t t16 = (uint8_t)(t15 == ((uint8_t)0ULL));
                if (!t16) {
                    goto gm_lb5;
                }
                gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
                gm_l3 = t17;
                void * t18 = gm_l0;
                void * t19 = gm_l0;
                gm_tl874t2atnlh3 t20 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t19));
                gm_b16_8 t21 = gm_l3;
                gm_tnpifv20irnph t22;
                GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t21);
                gm_b16_8 t23 = gm_f_format_pb6f6q3((void *)NULL, cx, NULL, t22);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
                gm_b0_1 t25 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t18, t20, t24);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                    ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
            }
gm_lb5:;
        }
gm_lb4:;
    }
    {
        void * t26 = gm_l0;
        gm_t1s75i08qtptd t27 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l2));
        void * t28 = gm_l0;
        uint32_t t29 = gm_l1;
        gm_tgred596vnmpr t30;
        GM_ST(uint8_t, (uint8_t *)&t30 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t30 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t30 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t30 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t30 + 56, 0);
        GM_ST(uint64_t, (uint8_t *)&t30 + 64, 0);
        GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)46ULL));
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t30 + 8), t27);
        gm_tl874t2atnlh3 t31 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t28, t29));
        gm_t5si4verbkncp t32;
        gm_f_mk_expr_53qj7nd((void *)&t32, t26, &t30, GM_CONV(gm_cseahvg8v7p0vs, t31));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t32);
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
__attribute__((aligned(4))) void gm_f_parse_dot_suffix_1fk204i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_parse_dot_suffix_1fk204i F;
    void * gm_l0; /* p */
    uint32_t gm_l2; /* start */
    gm_tl874t2atnlh3 gm_l3; /* at */
    gm_b16_8 gm_l4; /* n */
    gm_t9qkh0rsooc8d gm_l5; /* k */
    gm_t08olq97rscn3 gm_l6; /* name */
    void * gm_l7; /* l */
    uint32_t gm_l8; /* index */
    uint64_t gm_l9; /* v */
    GM_STACK_CHECK(&F, 1446u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_t5asan7c3lidi gm_l10;
    gm_t3fcbuehh3bs2 gm_l11;
    gm_tf5srh4mp4b3i gm_l12;
    uint8_t gm_l13;
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)&F.l1) + 80) + 4));
    gm_l2 = t12;
    {
        void * t13 = gm_l0;
        gm_tm4pc0emhrv1g t14;
        gm_f_bump_q2i40re((void *)&t14, t13);
    }
    void * t15 = gm_l0;
    gm_tl874t2atnlh3 t16 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t15));
    gm_l3 = t16;
    {
        void * t17 = gm_l0;
        gm_f_kind_k239kpg((void *)&gm_l11, t17);
    }
    {
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)0ULL));
            if (!t19) {
                goto gm_lb2;
            }
            gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l11) + 8));
            gm_l4 = t20;
            {
                void * t21 = gm_l0;
                gm_tm4pc0emhrv1g t22;
                gm_f_bump_q2i40re((void *)&t22, t21);
            }
            {
                void * t23 = gm_l0;
                void * t24 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l1)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t25 = gm_l4;
                gm_tl874t2atnlh3 t26 = gm_l3;
                gm_t08olq97rscn3 t27;
                GM_ST(uint32_t, (uint8_t *)&t27 + 28, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t27 + 0), t25);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t27 + 16), t26);
                gm_tioie2ju3q4ul t28;
                GM_ST(void *, ((uint8_t *)&t28 + 0), t24);
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t28 + 8), t27);
                void * t29 = gm_l0;
                uint32_t t30 = gm_l2;
                gm_tgred596vnmpr t31;
                GM_ST(uint8_t, (uint8_t *)&t31 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t31 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t31 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t31 + 48, 0);
                GM_ST(uint64_t, (uint8_t *)&t31 + 56, 0);
                GM_ST(uint64_t, (uint8_t *)&t31 + 64, 0);
                GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)21ULL));
                GM_ST(gm_tioie2ju3q4ul, ((uint8_t *)&t31 + 8), t28);
                gm_tl874t2atnlh3 t32 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t29, t30));
                gm_t5si4verbkncp t33;
                gm_f_mk_expr_53qj7nd((void *)&t33, t23, &t31, GM_CONV(gm_cseahvg8v7p0vs, t32));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t33);
                goto gm_fdone;
            }
        }
gm_lb2:;
        {
            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)2ULL));
            if (!t35) {
                goto gm_lb3;
            }
            gm_t9qkh0rsooc8d t36 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l11) + 8));
            gm_l5 = t36;
            {
                void * t37 = gm_l0;
                gm_t9qkh0rsooc8d t38 = gm_l5;
                gm_f_keyword_as_name_ipm23p9((void *)&gm_l6, (void *)NULL, cx, NULL, t37, t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t39 = gm_l0;
                void * t40 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l1)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t08olq97rscn3 t41 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l6));
                gm_tioie2ju3q4ul t42;
                GM_ST(void *, ((uint8_t *)&t42 + 0), t40);
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t42 + 8), t41);
                void * t43 = gm_l0;
                uint32_t t44 = gm_l2;
                gm_tgred596vnmpr t45;
                GM_ST(uint8_t, (uint8_t *)&t45 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t45 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t45 + 48, 0);
                GM_ST(uint64_t, (uint8_t *)&t45 + 56, 0);
                GM_ST(uint64_t, (uint8_t *)&t45 + 64, 0);
                GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)21ULL));
                GM_ST(gm_tioie2ju3q4ul, ((uint8_t *)&t45 + 8), t42);
                gm_tl874t2atnlh3 t46 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t43, t44));
                gm_t5si4verbkncp t47;
                gm_f_mk_expr_53qj7nd((void *)&t47, t39, &t45, GM_CONV(gm_cseahvg8v7p0vs, t46));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t47);
                goto gm_fdone;
            }
        }
gm_lb3:;
        {
            uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)3ULL));
            if (!t49) {
                goto gm_lb4;
            }
            void * t50 = GM_LD(void *, (((uint8_t *)&gm_l11) + 8));
            gm_l7 = t50;
            {
                void * t51 = gm_l0;
                gm_tm4pc0emhrv1g t52;
                gm_f_bump_q2i40re((void *)&t52, t51);
            }
            gm_l8 = ((uint32_t)0ULL);
            {
                {
                    void * t53 = gm_l7;
                    gm_tf5srh4mp4b3i t54 = gm_f_to_u64_m01t1da(&(*(gm_tbci5ospk5nnn *)((uint8_t *)t53)));
                    gm_l12 = t54;
                    uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l12))[8] != 0);
                    if (!t55) {
                        goto gm_lb6;
                    }
                    uint64_t t56 = GM_LD(uint64_t, ((uint8_t *)&gm_l12));
                    gm_l9 = t56;
                    uint64_t t57 = gm_l9;
                    uint8_t t58 = (t57 <= ((uint64_t)4294967295ULL));
                    if (!t58) {
                        goto gm_lb6;
                    }
                    void * t59 = gm_l7;
                    {
                        {
                            uint8_t t60 = (uint8_t)(((((uint8_t *)t59) + 48))[8] != 0);
                            if (t60) {
                                goto gm_lb8;
                            }
                            gm_l13 = ((uint8_t)1);
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            gm_l13 = ((uint8_t)0);
                            goto gm_lb7;
                        }
gm_lb9:;
                        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 410, 64);
                    }
gm_lb7:;
                    uint8_t t61 = gm_l13;
                    if (!t61) {
                        goto gm_lb6;
                    }
                    uint64_t t62 = gm_l9;
                    if (!((uint64_t)(t62) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src0dtioet3p4f6, 411, 25);
                    uint32_t t63 = (uint32_t)t62;
                    gm_l8 = t63;
                    goto gm_lb5;
                }
gm_lb6:;
                void * t64 = gm_l0;
                gm_tl874t2atnlh3 t65 = gm_l3;
                gm_b16_8 t66;
                GM_ST(void *, (uint8_t *)&t66, (void *)(gm_sbckhsd8r0nr0));
                GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(19));
                gm_b0_1 t67 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t64, t65, t66);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb5:;
            {
                void * t68 = gm_l0;
                void * t69 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l1)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t70 = gm_l8;
                gm_tl874t2atnlh3 t71 = gm_l3;
                gm_tupk62cr6lbdu t72;
                GM_ST(void *, ((uint8_t *)&t72 + 0), t69);
                GM_ST(uint32_t, ((uint8_t *)&t72 + 8), t70);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t72 + 12), t71);
                void * t73 = gm_l0;
                uint32_t t74 = gm_l2;
                gm_tgred596vnmpr t75;
                memset(&t75, 0, sizeof t75);
                GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)22ULL));
                GM_ST(gm_tupk62cr6lbdu, ((uint8_t *)&t75 + 8), t72);
                gm_tl874t2atnlh3 t76 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t73, t74));
                gm_t5si4verbkncp t77;
                gm_f_mk_expr_53qj7nd((void *)&t77, t68, &t75, GM_CONV(gm_cseahvg8v7p0vs, t76));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t77);
                goto gm_fdone;
            }
        }
gm_lb4:;
        {
            void * t78 = gm_l0;
            gm_b16_8 t79;
            GM_ST(void *, (uint8_t *)&t79, (void *)(gm_s8vhc5kn5i8tv));
            GM_ST(uintptr_t, (uint8_t *)&t79 + 8, (uintptr_t)(37));
            gm_b0_1 t80 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t78, t79);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 398, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l10), 104);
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
inline __attribute__((aligned(4))) void gm_f_parse_expr_bkb2n6e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_expr_bkb2n6e F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 43u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l1;
    {
        void * t4 = gm_l0;
        gm_t9qkh0rsooc8d t5 = gm_f_enter_5bf793b((void *)NULL, cx, NULL, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l1 = t5;
        uint8_t t6 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
        if (t6) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        void * t7 = gm_l0;
        gm_f_parse_logic_ajejref((void *)&F.ret, (void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
        goto gm_ld3_1;
    }
    {
        void * t8 = gm_l0;
        gm_f_leave_rb20u32(t8);
    }
    goto gm_ls9;
gm_ld3_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t10 = gm_l0;
        gm_f_leave_rb20u32(t10);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls9:;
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
inline __attribute__((aligned(4))) void gm_f_parse_head_expr_6sofdhn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_head_expr_6sofdhn F;
    void * gm_l0; /* p */
    gm_toh0ootodhjue gm_l1; /* old */
    GM_STACK_CHECK(&F, 55u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t4 = gm_l0;
        gm_toh0ootodhjue t5;
        GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)1));
        GM_ST(uint8_t, ((uint8_t *)&t5 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t5 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t6 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t4, GM_CONV(gm_cs3cuou245tr5f, t5)));
        gm_l1 = t6;
        void * t7 = gm_l0;
        gm_f_parse_expr_bkb2n6e((void *)&F.ret, (void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
        goto gm_ld3_1;
    }
    {
        void * t8 = gm_l0;
        gm_toh0ootodhjue t9 = gm_l1;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t8) + 128), t9);
    }
    goto gm_ls10;
gm_ld3_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t11 = gm_l0;
        gm_toh0ootodhjue t12 = gm_l1;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t11) + 128), t12);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls10:;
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
inline __attribute__((aligned(4))) void gm_f_parse_import_s1hv231(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_import_s1hv231 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_tibupt4dmcqai gm_l2; /* l */
    GM_STACK_CHECK(&F, 554u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l3;
    gm_t3fcbuehh3bs2 gm_l4;
    void * t4 = gm_l0;
    uint32_t t5 = gm_f_lo_fp82gt4(t4);
    gm_l1 = t5;
    {
        void * t6 = gm_l0;
        gm_tm4pc0emhrv1g t7;
        gm_f_bump_q2i40re((void *)&t7, t6);
    }
    {
        {
            {
                void * t8 = gm_l0;
                gm_f_kind_k239kpg((void *)&gm_l4, t8);
            }
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)5ULL));
            if (!t10) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l2), (((uint8_t *)&gm_l4) + 8), 24);
            }
            {
                void * t11 = gm_l0;
                gm_tm4pc0emhrv1g t12;
                gm_f_bump_q2i40re((void *)&t12, t11);
            }
            {
                void * t13 = gm_l0;
                gm_tibupt4dmcqai t14 = GM_LD(gm_tibupt4dmcqai, ((uint8_t *)&gm_l2));
                void * t15 = gm_l0;
                uint32_t t16 = gm_l1;
                gm_tgred596vnmpr t17;
                memset(&t17, 0, sizeof t17);
                GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)37ULL));
                GM_ST(gm_tibupt4dmcqai, ((uint8_t *)&t17 + 8), t14);
                gm_tl874t2atnlh3 t18 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t15, t16));
                gm_t5si4verbkncp t19;
                gm_f_mk_expr_53qj7nd((void *)&t19, t13, &t17, GM_CONV(gm_cseahvg8v7p0vs, t18));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t19);
                goto gm_fdone;
            }
            gm_l3 = GM_ZERO(gm_t5asan7c3lidi);
            goto gm_lb1;
        }
gm_lb2:;
        void * t20 = gm_l0;
        gm_b16_8 t21;
        GM_ST(void *, (uint8_t *)&t21, (void *)(gm_s8sl52ot187i2));
        GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(49));
        gm_b0_1 t22 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t20, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
        gm_l3 = GM_ZERO(gm_t5asan7c3lidi);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l3), 104);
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
inline __attribute__((aligned(4))) void gm_f_parse_intrinsic_4ou54h3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_intrinsic_4ou54h3 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l2; /* sym */
    gm_t08olq97rscn3 gm_l3; /* name */
    gm_th2lqbo77pvsc gm_l4; /* args */
    GM_STACK_CHECK(&F, 957u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l5;
    gm_thk954m1ol1ig gm_l6;
    gm_th2lqbo77pvsc gm_l7;
    {
        void * t6 = gm_l0;
        gm_f_bump_q2i40re((void *)&F.l1, t6);
    }
    {
        {
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)6ULL));
            if (!t8) {
                goto gm_lb2;
            }
            gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
            gm_l2 = t9;
            {
                gm_b16_8 t10 = gm_l2;
                gm_tl874t2atnlh3 t11 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 32));
                GM_ST(uint32_t, (uint8_t *)&gm_l3 + 28, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l3 + 0), t10);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&gm_l3 + 16), t11);
            }
            {
                {
                    gm_b16_8 t12 = gm_l2;
                    gm_b16_8 t13;
                    GM_ST(void *, (uint8_t *)&t13, (void *)(gm_snoai0j6d9u36));
                    GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(6));
                    uint8_t t14 = (gm_eq0iqiubfm7e(((uint8_t *)&t12), ((uint8_t *)&t13)));
                    if (!t14) {
                        goto gm_lb4;
                    }
                    void * t15 = gm_l0;
                    gm_t9qkh0rsooc8d t16;
                    GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)62ULL));
                    uint8_t t17 = gm_f_at_54906rm(t15, t16);
                    uint8_t t18 = (uint8_t)!t17;
                    if (!t18) {
                        goto gm_lb4;
                    }
                    {
                        void * t19 = gm_l0;
                        gm_b16_8 t20;
                        GM_ST(void *, (uint8_t *)&t20, (void *)(gm_snoai0j6d9u36));
                        GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(6));
                        gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 32));
                        gm_t08olq97rscn3 t22;
                        GM_ST(uint32_t, (uint8_t *)&t22 + 28, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t20);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t22 + 16), t21);
                        gm_tl874t2atnlh3 t23 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 32));
                        gm_tgred596vnmpr t24;
                        memset(&t24, 0, sizeof t24);
                        GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)6ULL));
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t24 + 8), t22);
                        gm_t5si4verbkncp t25;
                        gm_f_mk_expr_53qj7nd((void *)&t25, t19, &t24, GM_CONV(gm_cseahvg8v7p0vs, t23));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t25);
                        goto gm_fdone;
                    }
                }
gm_lb4:;
            }
gm_lb3:;
            {
                memset(&gm_l4, 0, sizeof gm_l4);
            }
            void * t26 = gm_l0;
            gm_t9qkh0rsooc8d t27;
            GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)62ULL));
            uint8_t t28 = gm_f_at_54906rm(t26, t27);
            if (t28) {
                {
                    void * t29 = gm_l0;
                    gm_f_parse_call_args_32e205h((void *)&gm_l6, (void *)NULL, cx, NULL, t29);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t30 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
                if (t30) {
                } else {
                    memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                    ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&gm_l7), (((uint8_t *)&gm_l6) + 8), 24);
                }
                {
                    gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
                    GM_ST(uint8_t, (uint8_t *)&gm_l4 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l4 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l4 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l4), t31);
                    ((uint8_t *)&gm_l4)[16] = 1;
                }
            }
            {
                void * t32 = gm_l0;
                gm_t08olq97rscn3 t33 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l3));
                gm_th2lqbo77pvsc t34 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l4));
                gm_tet9guhev5r4u t35;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t35 + 0), t33);
                GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t35 + 32), t34);
                void * t36 = gm_l0;
                uint32_t t37 = GM_LD(uint32_t, ((((uint8_t *)&F.l1) + 32) + 4));
                gm_tgred596vnmpr t38;
                GM_ST(uint8_t, (uint8_t *)&t38 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t38 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t38 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t38 + 64, 0);
                GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)48ULL));
                GM_ST(gm_tet9guhev5r4u, ((uint8_t *)&t38 + 8), t35);
                gm_tl874t2atnlh3 t39 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t36, t37));
                gm_t5si4verbkncp t40;
                gm_f_mk_expr_53qj7nd((void *)&t40, t32, &t38, GM_CONV(gm_cseahvg8v7p0vs, t39));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t40);
                goto gm_fdone;
            }
            gm_l5 = GM_ZERO(gm_t5asan7c3lidi);
            goto gm_lb1;
        }
gm_lb2:;
        void * t41 = gm_l0;
        gm_b16_8 t42;
        GM_ST(void *, (uint8_t *)&t42, (void *)(gm_sjrimf03ml0ct));
        GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(12));
        gm_b0_1 t43 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t41, t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
        gm_l5 = GM_ZERO(gm_t5asan7c3lidi);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l5), 104);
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
__attribute__((aligned(4))) void gm_f_parse_logic_ajejref(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_logic_ajejref F;
    void * gm_l0; /* p */
    gm_tt7vn9ehj0acr gm_l1; /* chain */
    gm_ts6oqppjh0ba3 gm_l3; /* op */
    gm_b16_8 gm_l4; /* word */
    void * gm_l6; /* operand */
    gm_t08olq97rscn3 gm_l7; /* name */
    gm_tl874t2atnlh3 gm_l9; /* whole */
    GM_STACK_CHECK(&F, 2111u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    gm_t4jn8fl3lmk5k gm_l15;
    gm_t5asan7c3lidi gm_l16;
    gm_t5asan7c3lidi gm_l17;
    gm_t5asan7c3lidi gm_l18;
    gm_t5asan7c3lidi gm_l19;
    void * t14 = gm_l0;
    gm_tt7vn9ehj0acr t15 = GM_LD(gm_tt7vn9ehj0acr, (((uint8_t *)t14) + 216));
    gm_l1 = t15;
    void * t16 = gm_l0;
    gm_tt7vn9ehj0acr t17;
    memset(&t17, 0, sizeof t17);
    GM_ST(gm_tt7vn9ehj0acr, (((uint8_t *)t16) + 216), t17);
    {
        void * t18 = gm_l0;
        gm_f_parse_not_a8b3gjf((void *)&gm_l12, (void *)NULL, cx, NULL, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t19 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t19) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l12) + 8), 96);
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                gm_ts6oqppjh0ba3 t20;
                GM_ST(uint8_t, (uint8_t *)&t20 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)20ULL));
                gm_l3 = t20;
                void * t21 = gm_l0;
                gm_t9qkh0rsooc8d t22;
                GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)20ULL));
                uint8_t t23 = gm_f_at_kw_p0r3sr9(t21, t22);
                if (t23) {
                    gm_ts6oqppjh0ba3 t24;
                    GM_ST(uint8_t, (uint8_t *)&t24 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)21ULL));
                    gm_l3 = t24;
                } else {
                    void * t25 = gm_l0;
                    gm_t9qkh0rsooc8d t26;
                    GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)0ULL));
                    uint8_t t27 = gm_f_at_kw_p0r3sr9(t25, t26);
                    uint8_t t28 = (uint8_t)!t27;
                    if (t28) {
                        gm_l13 = ((uint8_t)1);
                    } else {
                        void * t29 = gm_l0;
                        uint8_t t30 = GM_LD(uint8_t, ((((uint8_t *)t29) + 128) + 1));
                        gm_l13 = t30;
                    }
                    uint8_t t31 = gm_l13;
                    if (t31) {
                        goto gm_lb1;
                    }
                }
                gm_ts6oqppjh0ba3 t32 = gm_l3;
                uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&t32) + 0));
                uint8_t t34 = (uint8_t)((t33 == ((uint8_t)21ULL)));
                gm_ts6oqppjh0ba3 t35;
                GM_ST(uint8_t, (uint8_t *)&t35 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)21ULL));
                if (t34) {
                    gm_b16_8 t36;
                    GM_ST(void *, (uint8_t *)&t36, (void *)(gm_spi47lg4tr80j));
                    GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(2));
                    gm_l4 = t36;
                } else {
                    gm_b16_8 t37;
                    GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s920dpvvv6cej));
                    GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(3));
                    gm_l4 = t37;
                }
                {
                    {
                        uint8_t t38 = (uint8_t)((((uint8_t *)&gm_l1))[2] != 0);
                        if (t38) {
                            goto gm_lb5;
                        }
                        gm_l14 = ((uint8_t)1);
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        gm_l14 = ((uint8_t)0);
                        goto gm_lb4;
                    }
gm_lb6:;
                    gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 796, 12);
                }
gm_lb4:;
                uint8_t t39 = gm_l14;
                if (t39) {
                    gm_ts6oqppjh0ba3 t40 = gm_l3;
                    gm_tt7vn9ehj0acr t41;
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t41), t40);
                    ((uint8_t *)&t41)[2] = 1;
                    gm_l1 = t41;
                } else {
                    gm_tt7vn9ehj0acr t42 = gm_l1;
                    gm_ts6oqppjh0ba3 t43 = gm_l3;
                    gm_tt7vn9ehj0acr t44;
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t44), t43);
                    ((uint8_t *)&t44)[2] = 1;
                    uint8_t t45 = (!gm_eqcdhc1ipuua(((uint8_t *)&t42), ((uint8_t *)&t44)));
                    if (t45) {
                        void * t46 = gm_l0;
                        void * t47 = gm_l0;
                        gm_tl874t2atnlh3 t48 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t47));
                        gm_b16_8 t49;
                        GM_ST(void *, (uint8_t *)&t49, (void *)(gm_snemlnnsbdb13));
                        GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(45));
                        gm_b0_1 t50 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t46, t48, t49);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                }
                {
                    memset(&F.l5, 0, sizeof F.l5);
                }
                {
                    {
                        uint8_t t51 = GM_LD(uint8_t, ((((uint8_t *)&F.l2) + 8) + 0));
                        uint8_t t52 = (uint8_t)(t51 == ((uint8_t)12ULL));
                        if (!t52) {
                            goto gm_lb8;
                        }
                        uint8_t t53 = GM_LD(uint8_t, (((((uint8_t *)&F.l2) + 8) + 8) + 0));
                        uint8_t t54 = (uint8_t)(t53 == ((uint8_t)4ULL));
                        if (!t54) {
                            goto gm_lb8;
                        }
                        void * t55 = GM_LD(void *, (((((uint8_t *)&F.l2) + 8) + 8) + 8));
                        gm_l6 = t55;
                        {
                            gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l2) + 80));
                            void * t57 = gm_l0;
                            gm_tl874t2atnlh3 t58 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t57));
                            gm_tl874t2atnlh3 t59 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t56), GM_CONV(gm_cseahvg8v7p0vs, t58)));
                            uint32_t t60 = GM_LD(uint32_t, ((((uint8_t *)&F.l2) + 80) + 8));
                            void * t61 = gm_l6;
                            uint32_t t62 = GM_LD(uint32_t, ((((uint8_t *)t61) + 80) + 4));
                            gm_b16_8 t63 = gm_l4;
                            gm_tfsuoomh8f1m3 t64;
                            GM_ST(uint32_t, (uint8_t *)&t64 + 20, 0);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t64 + 0), t59);
                            GM_ST(uint32_t, ((uint8_t *)&t64 + 12), t60);
                            GM_ST(uint32_t, ((uint8_t *)&t64 + 16), t62);
                            GM_ST(gm_b16_8, ((uint8_t *)&t64 + 24), t63);
                            GM_ST(uint8_t, (uint8_t *)&F.l5 + 41, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l5 + 42, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l5 + 44, 0);
                            GM_ST(gm_tfsuoomh8f1m3, ((uint8_t *)&F.l5), t64);
                            ((uint8_t *)&F.l5)[40] = 1;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                {
                    void * t65 = gm_l0;
                    gm_tm4pc0emhrv1g t66;
                    gm_f_bump_q2i40re((void *)&t66, t65);
                }
                {
                    {
                        void * t67 = gm_l0;
                        uint8_t t68 = gm_f_nth_is_name_oqhoobd(t67, ((uint64_t)0ULL));
                        if (!t68) {
                            goto gm_lb10;
                        }
                        void * t69 = gm_l0;
                        gm_t9qkh0rsooc8d t70;
                        GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)60ULL));
                        uint8_t t71 = gm_f_nth_is_3fgqmcb(t69, ((uint64_t)1ULL), t70);
                        if (!t71) {
                            goto gm_lb10;
                        }
                        {
                            void * t72 = gm_l0;
                            gm_b16_8 t73;
                            GM_ST(void *, (uint8_t *)&t73, (void *)(gm_s1pvh8pfrs3ir));
                            GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(6));
                            gm_f_parse_name_figjvbe((void *)&gm_l15, (void *)NULL, cx, NULL, t72, t73);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t74 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                        if (t74) {
                        } else {
                            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l7), (((uint8_t *)&gm_l15) + 8), 32);
                        }
                        {
                            void * t75 = gm_l0;
                            gm_tm4pc0emhrv1g t76;
                            gm_f_bump_q2i40re((void *)&t76, t75);
                        }
                        void * t77 = gm_l0;
                        gm_t9qkh0rsooc8d t78;
                        GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)66ULL));
                        uint8_t t79 = gm_f_at_54906rm(t77, t78);
                        uint8_t t80 = (uint8_t)!t79;
                        if (t80) {
                            void * t81 = gm_l0;
                            gm_ts6oqppjh0ba3 t82 = gm_l3;
                            gm_tt7vn9ehj0acr t83;
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t83), t82);
                            ((uint8_t *)&t83)[2] = 1;
                            GM_ST(gm_tt7vn9ehj0acr, (((uint8_t *)t81) + 216), t83);
                        }
                        {
                            void * t84 = gm_l0;
                            gm_f_parse_body_ceee9qv((void *)&gm_l16, (void *)NULL, cx, NULL, t84);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t85 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
                        if (t85) {
                        } else {
                            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&F.l8), (((uint8_t *)&gm_l16) + 8), 96);
                        }
                        void * t86 = gm_l0;
                        gm_tt7vn9ehj0acr t87;
                        memset(&t87, 0, sizeof t87);
                        GM_ST(gm_tt7vn9ehj0acr, (((uint8_t *)t86) + 216), t87);
                        gm_tl874t2atnlh3 t88 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l2) + 80));
                        gm_tl874t2atnlh3 t89 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l8) + 80));
                        gm_tl874t2atnlh3 t90 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t88), GM_CONV(gm_cseahvg8v7p0vs, t89)));
                        gm_l9 = t90;
                        {
                            void * t91 = gm_l0;
                            void * t92 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l2)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t08olq97rscn3 t93 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l7));
                            gm_t1s75i08qtptd t94;
                            GM_ST(uint8_t, (uint8_t *)&t94 + 33, 0);
                            GM_ST(uint16_t, (uint8_t *)&t94 + 34, 0);
                            GM_ST(uint32_t, (uint8_t *)&t94 + 36, 0);
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t94), t93);
                            ((uint8_t *)&t94)[32] = 1;
                            void * t95 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_ts6oqppjh0ba3 t96 = gm_l3;
                            uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&t96) + 0));
                            uint8_t t98 = (uint8_t)((t97 == ((uint8_t)20ULL)));
                            gm_tjmgfr376jbv2 t99;
                            GM_ST(uint8_t, (uint8_t *)&t99 + 57, 0);
                            GM_ST(uint16_t, (uint8_t *)&t99 + 58, 0);
                            GM_ST(uint32_t, (uint8_t *)&t99 + 60, 0);
                            GM_ST(void *, ((uint8_t *)&t99 + 0), t92);
                            GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t99 + 8), t94);
                            GM_ST(void *, ((uint8_t *)&t99 + 48), t95);
                            GM_ST(uint8_t, ((uint8_t *)&t99 + 56), t98);
                            gm_tl874t2atnlh3 t100 = gm_l9;
                            gm_ts6oqppjh0ba3 t101;
                            GM_ST(uint8_t, (uint8_t *)&t101 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t101 + 0), ((uint8_t)20ULL));
                            gm_tgred596vnmpr t102;
                            GM_ST(uint8_t, (uint8_t *)&t102 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t102 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t102 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t102 + 0), ((uint8_t)14ULL));
                            GM_ST(gm_tjmgfr376jbv2, ((uint8_t *)&t102 + 8), t99);
                            gm_f_mk_expr_53qj7nd((void *)&F.l2, t91, &t102, GM_CONV(gm_cseahvg8v7p0vs, t100));
                        }
                        {
                            void * t103 = gm_l0;
                            uint32_t t104 = GM_LD(uint32_t, ((((uint8_t *)&F.l2) + 80) + 8));
                            gm_b0_1 t105 = gm_f_report_ambiguous_try_9uehp8h((void *)NULL, cx, NULL, t103, &(*(gm_ta8ukqal7r82a *)((uint8_t *)&F.l5)), t104);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb3;
                    }
gm_lb10:;
                }
gm_lb9:;
                {
                    {
                        void * t106 = gm_l0;
                        gm_t9qkh0rsooc8d t107;
                        GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)66ULL));
                        uint8_t t108 = gm_f_at_54906rm(t106, t107);
                        if (!t108) {
                            goto gm_lb12;
                        }
                        void * t109 = gm_l0;
                        uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)t109) + 128));
                        uint8_t t111 = (uint8_t)!t110;
                        if (!t111) {
                            goto gm_lb12;
                        }
                        void * t112 = gm_l0;
                        uint8_t t113 = gm_f_case_block_ahead_aoragsv((void *)NULL, cx, NULL, t112);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        if (t113) {
                            {
                                void * t114 = gm_l0;
                                gm_ts6oqppjh0ba3 t115 = gm_l3;
                                gm_t5si4verbkncp t116 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
                                gm_f_parse_case_block_qu5q0eo((void *)&gm_l17, (void *)NULL, cx, NULL, t114, &t116, t115);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t117 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
                            if (t117) {
                            } else {
                                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            {
                                memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l17) + 8), 96);
                            }
                        } else {
                            {
                                void * t118 = gm_l0;
                                gm_f_parse_block_expr_0j6b78q((void *)&gm_l18, (void *)NULL, cx, NULL, t118);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t119 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                            if (t119) {
                            } else {
                                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            {
                                memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l18) + 8), 96);
                            }
                            {
                                void * t120 = gm_l0;
                                gm_ts6oqppjh0ba3 t121 = gm_l3;
                                gm_t5si4verbkncp t122 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
                                gm_t5si4verbkncp t123 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l10));
                                gm_f_binary_41fr5r5((void *)&F.l2, (void *)NULL, cx, NULL, t120, t121, &t122, &t123);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
                        void * t124 = gm_l0;
                        uint32_t t125 = GM_LD(uint32_t, ((((uint8_t *)&F.l2) + 80) + 8));
                        gm_b0_1 t126 = gm_f_report_ambiguous_try_9uehp8h((void *)NULL, cx, NULL, t124, &(*(gm_ta8ukqal7r82a *)((uint8_t *)&F.l5)), t125);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb3;
                    }
gm_lb12:;
                }
gm_lb11:;
                {
                    void * t127 = gm_l0;
                    gm_f_parse_not_a8b3gjf((void *)&gm_l19, (void *)NULL, cx, NULL, t127);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t128 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
                if (t128) {
                } else {
                    memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                    ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&F.l11), (((uint8_t *)&gm_l19) + 8), 96);
                }
                {
                    void * t129 = gm_l0;
                    gm_ts6oqppjh0ba3 t130 = gm_l3;
                    gm_t5si4verbkncp t131 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
                    gm_t5si4verbkncp t132 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l11));
                    gm_f_binary_41fr5r5((void *)&F.l2, (void *)NULL, cx, NULL, t129, t130, &t131, &t132);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t133 = gm_l0;
                    uint32_t t134 = GM_LD(uint32_t, ((((uint8_t *)&F.l2) + 80) + 8));
                    gm_b0_1 t135 = gm_f_report_ambiguous_try_9uehp8h((void *)NULL, cx, NULL, t133, &(*(gm_ta8ukqal7r82a *)((uint8_t *)&F.l5)), t134);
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
        gm_t5si4verbkncp t136 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t136);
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
extern __attribute__((aligned(4))) void gm_f_parse_mul_35e1t49(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_parse_not_a8b3gjf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_not_a8b3gjf F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    GM_STACK_CHECK(&F, 464u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l3;
    gm_t5asan7c3lidi gm_l4;
    {
        void * t4 = gm_l0;
        gm_t9qkh0rsooc8d t5;
        GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)18ULL));
        uint8_t t6 = gm_f_at_kw_p0r3sr9(t4, t5);
        uint8_t t7 = (uint8_t)!t6;
        if (t7) {
            void * t8 = gm_l0;
            gm_f_parse_cmp_q5clpig((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t8);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
        }
        void * t9 = gm_l0;
        uint32_t t10 = gm_f_lo_fp82gt4(t9);
        gm_l1 = t10;
        {
            void * t11 = gm_l0;
            gm_tm4pc0emhrv1g t12;
            gm_f_bump_q2i40re((void *)&t12, t11);
        }
        void * t13 = gm_l0;
        gm_t9qkh0rsooc8d t14 = gm_f_enter_5bf793b((void *)NULL, cx, NULL, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t14;
        uint8_t t15 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
        if (t15) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t16 = gm_l0;
            gm_f_parse_not_a8b3gjf((void *)&gm_l4, (void *)NULL, cx, NULL, t16);
            if (gm_unw.kind) {
                goto gm_ld3_1;
            }
        }
        uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
        if (t17) {
        } else {
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l4) + 8), 96);
        }
        {
            void * t18 = gm_l0;
            gm_t9qkh0rsooc8d t19;
            GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)5ULL));
            void * t20 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l2)));
            if (gm_unw.kind) {
                goto gm_ld3_1;
            }
            gm_t8ghgl2jj0qha t21;
            GM_ST(uint8_t, (uint8_t *)&t21 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t21 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t21 + 4, 0);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t21 + 0), t19);
            GM_ST(void *, ((uint8_t *)&t21 + 8), t20);
            void * t22 = gm_l0;
            uint32_t t23 = gm_l1;
            gm_tgred596vnmpr t24;
            memset(&t24, 0, sizeof t24);
            GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)12ULL));
            GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t24 + 8), t21);
            gm_tl874t2atnlh3 t25 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t22, t23));
            gm_t5si4verbkncp t26;
            gm_f_mk_expr_53qj7nd((void *)&t26, t18, &t24, GM_CONV(gm_cseahvg8v7p0vs, t25));
            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
            ((uint8_t *)&F.ret)[0] = 0;
            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.ret + 8), t26);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld3_1;
        }
    }
    {
        void * t27 = gm_l0;
        gm_f_leave_rb20u32(t27);
    }
    goto gm_ls28;
gm_ld3_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t29 = gm_l0;
        gm_f_leave_rb20u32(t29);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls28:;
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
extern __attribute__((aligned(4))) void gm_f_parse_operand_o8cn39s(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_paren_sq1guoi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_parse_paren_sq1guoi F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* mode */
    uint32_t gm_l2; /* start */
    gm_toh0ootodhjue gm_l3; /* old */
    uint8_t gm_l5; /* comma */
    gm_tqs5p4n2tq19v gm_l6; /* named */
    uint32_t gm_l7; /* elem_start */
    uint8_t gm_l10; /* label */
    gm_tl874t2atnlh3 gm_l12; /* whole */
    GM_STACK_CHECK(&F, 2514u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t0u0j6voh3loe gm_l13;
    gm_tl874t2atnlh3 gm_l14;
    gm_t5asan7c3lidi gm_l15;
    gm_t5asan7c3lidi gm_l16;
    uint8_t gm_l17;
    gm_t4jn8fl3lmk5k gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    uint8_t gm_l21;
    gm_tl874t2atnlh3 gm_l22;
    gm_t5asan7c3lidi gm_l23;
    gm_t5asan7c3lidi gm_l24;
    gm_t0u0j6voh3loe gm_l25;
    uint8_t gm_l26;
    {
        {
            void * t23 = gm_l0;
            uint32_t t24 = gm_f_lo_fp82gt4(t23);
            gm_l2 = t24;
            void * t25 = gm_l0;
            gm_b16_8 t26;
            GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(0));
            gm_t9qkh0rsooc8d t27;
            GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)62ULL));
            gm_t0u0j6voh3loe t28 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t25, t27, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t28;
            uint8_t t29 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
            if (t29) {
            } else {
                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            gm_tl874t2atnlh3 t30 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l13) + 4));
            void * t31 = gm_l0;
            gm_toh0ootodhjue t32;
            GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t32 + 1), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t32 + 2), ((uint8_t)0));
            gm_toh0ootodhjue t33 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t31, GM_CONV(gm_cs3cuou245tr5f, t32)));
            gm_l3 = t33;
            gm_trqfvmjtt4sij t34;
            gm_f_list_fvvkq82((void *)&t34, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_ld22_1;
            }
            F.l4 = t34;
            gm_l5 = ((uint8_t)0);
            gm_tqs5p4n2tq19v t35;
            memset(&t35, 0, sizeof t35);
            gm_l6 = t35;
            {
                for (;;) {
                    void * t36 = gm_l0;
                    gm_t9qkh0rsooc8d t37;
                    GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)63ULL));
                    uint8_t t38 = gm_f_at_54906rm(t36, t37);
                    uint8_t t39 = (uint8_t)!t38;
                    if (!t39) {
                        goto gm_lb2;
                    }
                    {
                        void * t40 = gm_l0;
                        uint32_t t41 = gm_f_lo_fp82gt4(t40);
                        gm_l7 = t41;
                        void * t42 = gm_l0;
                        gm_t9qkh0rsooc8d t43;
                        GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)50ULL));
                        uint8_t t44 = gm_f_at_54906rm(t42, t43);
                        if (t44) {
                            {
                                void * t45 = gm_l0;
                                gm_tm4pc0emhrv1g t46;
                                gm_f_bump_q2i40re((void *)&t46, t45);
                            }
                            gm_t9qkh0rsooc8d t47 = gm_l1;
                            uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&t47) + 0));
                            uint8_t t49 = (uint8_t)(!(t48 == ((uint8_t)0ULL)));
                            gm_t9qkh0rsooc8d t50;
                            GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)0ULL));
                            if (t49) {
                                void * t51 = gm_l0;
                                void * t52 = gm_l0;
                                uint32_t t53 = GM_LD(uint32_t, ((uint8_t *)t52));
                                uint32_t t54 = gm_l7;
                                void * t55 = gm_l0;
                                gm_tl874t2atnlh3 t56 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t55));
                                gm_l14 = t56;
                                uint32_t t57 = GM_LD(uint32_t, (((uint8_t *)&gm_l14) + 8));
                                gm_tl874t2atnlh3 t58;
                                GM_ST(uint32_t, ((uint8_t *)&t58 + 0), t53);
                                GM_ST(uint32_t, ((uint8_t *)&t58 + 4), t54);
                                GM_ST(uint32_t, ((uint8_t *)&t58 + 8), t57);
                                gm_b16_8 t59;
                                GM_ST(void *, (uint8_t *)&t59, (void *)(gm_shbaullahutpe));
                                GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(36));
                                gm_b0_1 t60 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t51, t58, t59);
                                if (gm_unw.kind) {
                                    goto gm_ld22_1;
                                }
                            }
                            gm_t9qkh0rsooc8d t61 = gm_l1;
                            uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&t61) + 0));
                            uint8_t t63 = (uint8_t)((t62 == ((uint8_t)0ULL)));
                            gm_t9qkh0rsooc8d t64;
                            GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)0ULL));
                            if (t63) {
                                void * t65 = gm_l0;
                                gm_f_parse_expr_bkb2n6e((void *)&gm_l15, (void *)NULL, cx, NULL, t65);
                                if (gm_unw.kind) {
                                    goto gm_ld22_1;
                                }
                            } else {
                                void * t66 = gm_l0;
                                gm_f_parse_type_2m93dtq((void *)&gm_l15, (void *)NULL, cx, NULL, t66);
                                if (gm_unw.kind) {
                                    goto gm_ld22_1;
                                }
                            }
                            {
                                memmove(((uint8_t *)&gm_l16), ((uint8_t *)&gm_l15), 104);
                            }
                            uint8_t t67 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
                            if (t67) {
                            } else {
                                memset(&F.ret, 0, sizeof F.ret);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld22_1;
                            }
                            {
                                memmove(((uint8_t *)&F.l8), (((uint8_t *)&gm_l16) + 8), 96);
                            }
                            {
                                void * t68 = (void *)((uint8_t *)&F.l4);
                                gm_t1s75i08qtptd t69;
                                memset(&t69, 0, sizeof t69);
                                gm_t5si4verbkncp t70 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l8));
                                gm_t73fjcitlc1g0 t71;
                                GM_ST(uint8_t, (uint8_t *)&t71 + 137, 0);
                                GM_ST(uint16_t, (uint8_t *)&t71 + 138, 0);
                                GM_ST(uint32_t, (uint8_t *)&t71 + 140, 0);
                                GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t71 + 0), t69);
                                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&t71 + 40), t70);
                                GM_ST(uint8_t, ((uint8_t *)&t71 + 136), ((uint8_t)1));
                                gm_b0_1 t72 = gm_f_push_l8mrumu((void *)NULL, cx, NULL, t68, &t71);
                                if (gm_unw.kind) {
                                    goto gm_ld22_1;
                                }
                            }
                            void * t73 = gm_l0;
                            gm_t9qkh0rsooc8d t74;
                            GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)57ULL));
                            uint8_t t75 = gm_f_eat_qmock9g(t73, t74);
                            gm_l5 = t75;
                            uint8_t t76 = gm_l5;
                            uint8_t t77 = (uint8_t)!t76;
                            if (t77) {
                                goto gm_lb2;
                            }
                            goto gm_lb4;
                        }
                        {
                            memset(&F.l9, 0, sizeof F.l9);
                        }
                        gm_t9qkh0rsooc8d t78 = gm_l1;
                        uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&t78) + 0));
                        uint8_t t80 = (uint8_t)((t79 == ((uint8_t)0ULL)));
                        gm_t9qkh0rsooc8d t81;
                        GM_ST(uint8_t, ((uint8_t *)&t81 + 0), ((uint8_t)0ULL));
                        if (t80) {
                            void * t82 = gm_l0;
                            gm_t3fcbuehh3bs2 t83;
                            gm_f_nth_c0r2nvs((void *)&t83, t82, ((uint64_t)2ULL));
                            gm_t9qkh0rsooc8d t84;
                            GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)31ULL));
                            gm_t9qkh0rsooc8d t85;
                            GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)12ULL));
                            gm_t9qkh0rsooc8d t86;
                            GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)30ULL));
                            gm_t3fcbuehh3bs2 t87;
                            GM_ST(uint8_t, (uint8_t *)&t87 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t87 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t87 + 4, 0);
                            GM_ST(uint8_t, (uint8_t *)&t87 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t87 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t87 + 12, 0);
                            GM_ST(uint64_t, (uint8_t *)&t87 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t87 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t87 + 0), ((uint8_t)2ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t87 + 8), t84);
                            gm_t3fcbuehh3bs2 t88;
                            GM_ST(uint8_t, (uint8_t *)&t88 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t88 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t88 + 4, 0);
                            GM_ST(uint8_t, (uint8_t *)&t88 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t88 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t88 + 12, 0);
                            GM_ST(uint64_t, (uint8_t *)&t88 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t88 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)2ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t88 + 8), t85);
                            gm_t3fcbuehh3bs2 t89;
                            GM_ST(uint8_t, (uint8_t *)&t89 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t89 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t89 + 4, 0);
                            GM_ST(uint8_t, (uint8_t *)&t89 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t89 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t89 + 12, 0);
                            GM_ST(uint64_t, (uint8_t *)&t89 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t89 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t89 + 0), ((uint8_t)2ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t89 + 8), t86);
                            gm_t41cj6gvba3r8 t90;
                            GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t90 + 0), t87);
                            GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t90 + 32), t88);
                            GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t90 + 64), t89);
                            uint8_t t91 = 0;
                            if (gm_eqt7ftn1841u(((uint8_t *)&t90) + 0, ((uint8_t *)&t83))) t91 = 1;
                            if (gm_eqt7ftn1841u(((uint8_t *)&t90) + 32, ((uint8_t *)&t83))) t91 = 1;
                            if (gm_eqt7ftn1841u(((uint8_t *)&t90) + 64, ((uint8_t *)&t83))) t91 = 1;
                            uint8_t t92 = (uint8_t)(t91);
                            gm_l17 = t92;
                        } else {
                            gm_l17 = ((uint8_t)0);
                        }
                        uint8_t t93 = gm_l17;
                        gm_l10 = t93;
                        {
                            {
                                void * t94 = gm_l0;
                                uint8_t t95 = gm_f_nth_is_name_oqhoobd(t94, ((uint64_t)0ULL));
                                if (!t95) {
                                    goto gm_lb6;
                                }
                                void * t96 = gm_l0;
                                gm_t9qkh0rsooc8d t97;
                                GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)56ULL));
                                uint8_t t98 = gm_f_nth_is_3fgqmcb(t96, ((uint64_t)1ULL), t97);
                                if (!t98) {
                                    goto gm_lb6;
                                }
                                uint8_t t99 = gm_l10;
                                uint8_t t100 = (uint8_t)!t99;
                                if (!t100) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t101 = gm_l0;
                                    gm_b16_8 t102;
                                    GM_ST(void *, (uint8_t *)&t102, (void *)(gm_s1pvh8pfrs3ir));
                                    GM_ST(uintptr_t, (uint8_t *)&t102 + 8, (uintptr_t)(6));
                                    gm_f_parse_name_figjvbe((void *)&gm_l18, (void *)NULL, cx, NULL, t101, t102);
                                    if (gm_unw.kind) {
                                        goto gm_ld22_1;
                                    }
                                }
                                uint8_t t103 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                                if (t103) {
                                } else {
                                    memset(&F.ret, 0, sizeof F.ret);
                                    ((uint8_t *)&F.ret)[0] = 1;
                                    GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                    goto gm_ld22_1;
                                }
                                {
                                    gm_t08olq97rscn3 t104 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l18) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&F.l9 + 33, 0);
                                    GM_ST(uint16_t, (uint8_t *)&F.l9 + 34, 0);
                                    GM_ST(uint32_t, (uint8_t *)&F.l9 + 36, 0);
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&F.l9), t104);
                                    ((uint8_t *)&F.l9)[32] = 1;
                                }
                                {
                                    void * t105 = gm_l0;
                                    gm_tm4pc0emhrv1g t106;
                                    gm_f_bump_q2i40re((void *)&t106, t105);
                                }
                                goto gm_lb5;
                            }
gm_lb6:;
                        }
gm_lb5:;
                        {
                            {
                                uint8_t t107 = (uint8_t)((((uint8_t *)&gm_l6))[1] != 0);
                                if (t107) {
                                    goto gm_lb8;
                                }
                                gm_l19 = ((uint8_t)1);
                                goto gm_lb7;
                            }
gm_lb8:;
                            {
                                gm_l19 = ((uint8_t)0);
                                goto gm_lb7;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 679, 12);
                        }
gm_lb7:;
                        uint8_t t108 = gm_l19;
                        if (t108) {
                            {
                                {
                                    uint8_t t109 = (uint8_t)((((uint8_t *)&F.l9))[32] != 0);
                                    if (t109) {
                                        goto gm_lb11;
                                    }
                                    gm_l20 = ((uint8_t)0);
                                    goto gm_lb10;
                                }
gm_lb11:;
                                {
                                    gm_l20 = ((uint8_t)1);
                                    goto gm_lb10;
                                }
gm_lb12:;
                                gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 680, 21);
                            }
gm_lb10:;
                            uint8_t t110 = gm_l20;
                            gm_tqs5p4n2tq19v t111;
                            GM_ST(uint8_t, ((uint8_t *)&t111), t110);
                            ((uint8_t *)&t111)[1] = 1;
                            gm_l6 = t111;
                        } else {
                            gm_tqs5p4n2tq19v t112 = gm_l6;
                            {
                                {
                                    uint8_t t113 = (uint8_t)((((uint8_t *)&F.l9))[32] != 0);
                                    if (t113) {
                                        goto gm_lb14;
                                    }
                                    gm_l21 = ((uint8_t)0);
                                    goto gm_lb13;
                                }
gm_lb14:;
                                {
                                    gm_l21 = ((uint8_t)1);
                                    goto gm_lb13;
                                }
gm_lb15:;
                                gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 681, 33);
                            }
gm_lb13:;
                            uint8_t t114 = gm_l21;
                            gm_tqs5p4n2tq19v t115;
                            GM_ST(uint8_t, ((uint8_t *)&t115), t114);
                            ((uint8_t *)&t115)[1] = 1;
                            uint8_t t116 = (!gm_eqebiqthsuot(((uint8_t *)&t112), ((uint8_t *)&t115)));
                            if (t116) {
                                void * t117 = gm_l0;
                                void * t118 = gm_l0;
                                uint32_t t119 = GM_LD(uint32_t, ((uint8_t *)t118));
                                uint32_t t120 = gm_l7;
                                void * t121 = gm_l0;
                                gm_tl874t2atnlh3 t122 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t121));
                                gm_l22 = t122;
                                uint32_t t123 = GM_LD(uint32_t, (((uint8_t *)&gm_l22) + 8));
                                gm_tl874t2atnlh3 t124;
                                GM_ST(uint32_t, ((uint8_t *)&t124 + 0), t119);
                                GM_ST(uint32_t, ((uint8_t *)&t124 + 4), t120);
                                GM_ST(uint32_t, ((uint8_t *)&t124 + 8), t123);
                                gm_b16_8 t125;
                                GM_ST(void *, (uint8_t *)&t125, (void *)(gm_sam3pd3469drv));
                                GM_ST(uintptr_t, (uint8_t *)&t125 + 8, (uintptr_t)(54));
                                gm_b0_1 t126 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t117, t124, t125);
                                if (gm_unw.kind) {
                                    goto gm_ld22_1;
                                }
                            }
                        }
                        gm_t9qkh0rsooc8d t127 = gm_l1;
                        uint8_t t128 = GM_LD(uint8_t, (((uint8_t *)&t127) + 0));
                        uint8_t t129 = (uint8_t)(!(t128 == ((uint8_t)0ULL)));
                        gm_t9qkh0rsooc8d t130;
                        GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)0ULL));
                        if (t129) {
                            void * t131 = gm_l0;
                            gm_f_parse_type_2m93dtq((void *)&gm_l23, (void *)NULL, cx, NULL, t131);
                            if (gm_unw.kind) {
                                goto gm_ld22_1;
                            }
                        } else {
                            void * t132 = gm_l0;
                            gm_f_parse_seq_expr_6up60aa((void *)&gm_l23, (void *)NULL, cx, NULL, t132);
                            if (gm_unw.kind) {
                                goto gm_ld22_1;
                            }
                        }
                        {
                            memmove(((uint8_t *)&gm_l24), ((uint8_t *)&gm_l23), 104);
                        }
                        uint8_t t133 = (uint8_t)!((((uint8_t *)&gm_l24))[0] != 0);
                        if (t133) {
                        } else {
                            memset(&F.ret, 0, sizeof F.ret);
                            ((uint8_t *)&F.ret)[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld22_1;
                        }
                        {
                            memmove(((uint8_t *)&F.l11), (((uint8_t *)&gm_l24) + 8), 96);
                        }
                        {
                            void * t134 = (void *)((uint8_t *)&F.l4);
                            gm_t1s75i08qtptd t135 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l9));
                            gm_t5si4verbkncp t136 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l11));
                            gm_t73fjcitlc1g0 t137;
                            GM_ST(uint8_t, (uint8_t *)&t137 + 137, 0);
                            GM_ST(uint16_t, (uint8_t *)&t137 + 138, 0);
                            GM_ST(uint32_t, (uint8_t *)&t137 + 140, 0);
                            GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t137 + 0), t135);
                            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&t137 + 40), t136);
                            GM_ST(uint8_t, ((uint8_t *)&t137 + 136), ((uint8_t)0));
                            gm_b0_1 t138 = gm_f_push_l8mrumu((void *)NULL, cx, NULL, t134, &t137);
                            if (gm_unw.kind) {
                                goto gm_ld22_1;
                            }
                        }
                        void * t139 = gm_l0;
                        gm_t9qkh0rsooc8d t140;
                        GM_ST(uint8_t, ((uint8_t *)&t140 + 0), ((uint8_t)57ULL));
                        uint8_t t141 = gm_f_eat_qmock9g(t139, t140);
                        gm_l5 = t141;
                        uint8_t t142 = gm_l5;
                        uint8_t t143 = (uint8_t)!t142;
                        if (t143) {
                            goto gm_lb2;
                        }
                    }
gm_lb4:;
                }
            }
gm_lb2:;
        }
        {
            void * t144 = gm_l0;
            gm_b16_8 t145;
            GM_ST(void *, (uint8_t *)&t145, (void *)(gm_sa3k87epai61e));
            GM_ST(uintptr_t, (uint8_t *)&t145 + 8, (uintptr_t)(24));
            gm_t9qkh0rsooc8d t146;
            GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)63ULL));
            gm_t0u0j6voh3loe t147 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t144, t146, t145);
            if (gm_unw.kind) {
                goto gm_ld22_1;
            }
            gm_l25 = t147;
            uint8_t t148 = (uint8_t)!((((uint8_t *)&gm_l25))[0] != 0);
            if (t148) {
            } else {
                memset(&F.ret, 0, sizeof F.ret);
                ((uint8_t *)&F.ret)[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                goto gm_ld22_1;
            }
            gm_tl874t2atnlh3 t149 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l25) + 4));
            void * t150 = gm_l0;
            uint32_t t151 = gm_l2;
            gm_tl874t2atnlh3 t152 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t150, t151));
            gm_l12 = t152;
            {
                {
                    uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                    uint8_t t154 = ((t153 == ((uint64_t)1ULL)));
                    if (!t154) {
                        goto gm_lb17;
                    }
                    uint8_t t155 = gm_l5;
                    uint8_t t156 = (uint8_t)!t155;
                    if (!t156) {
                        goto gm_lb17;
                    }
                    void * t157 = GM_LD(void *, ((uint8_t *)&F.l4));
                    uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t158)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t158, gm_src0dtioet3p4f6, 691, 41);
                    {
                        {
                            uint8_t t159 = (uint8_t)(((((uint8_t *)t157) + (uintptr_t)((uint64_t)0ULL) * 144))[32] != 0);
                            if (t159) {
                                goto gm_lb19;
                            }
                            gm_l26 = ((uint8_t)1);
                            goto gm_lb18;
                        }
gm_lb19:;
                        {
                            gm_l26 = ((uint8_t)0);
                            goto gm_lb18;
                        }
gm_lb20:;
                        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 691, 41);
                    }
gm_lb18:;
                    uint8_t t160 = gm_l26;
                    if (!t160) {
                        goto gm_lb17;
                    }
                    void * t161 = GM_LD(void *, ((uint8_t *)&F.l4));
                    uint64_t t162 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t162)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t162, gm_src0dtioet3p4f6, 691, 71);
                    uint8_t t163 = GM_LD(uint8_t, ((((uint8_t *)t161) + (uintptr_t)((uint64_t)0ULL) * 144) + 136));
                    uint8_t t164 = (uint8_t)!t163;
                    if (!t164) {
                        goto gm_lb17;
                    }
                    {
                        void * t165 = gm_l0;
                        void * t166 = GM_LD(void *, ((uint8_t *)&F.l4));
                        uint64_t t167 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t167)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t167, gm_src0dtioet3p4f6, 692, 37);
                        void * t168 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((((uint8_t *)t166) + (uintptr_t)((uint64_t)0ULL) * 144) + 40)));
                        if (gm_unw.kind) {
                            goto gm_ld22_1;
                        }
                        gm_tl874t2atnlh3 t169 = gm_l12;
                        gm_tgred596vnmpr t170;
                        memset(&t170, 0, sizeof t170);
                        GM_ST(uint8_t, ((uint8_t *)&t170 + 0), ((uint8_t)9ULL));
                        GM_ST(void *, ((uint8_t *)&t170 + 8), t168);
                        gm_t5si4verbkncp t171;
                        gm_f_mk_expr_53qj7nd((void *)&t171, t165, &t170, GM_CONV(gm_cseahvg8v7p0vs, t169));
                        GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                        ((uint8_t *)&F.ret)[0] = 0;
                        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.ret + 8), t171);
                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                        goto gm_ld22_1;
                    }
                }
gm_lb17:;
            }
gm_lb16:;
            void * t172 = gm_l0;
            gm_b16_8 t173 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
            gm_tl874t2atnlh3 t174 = gm_l12;
            gm_tgred596vnmpr t175;
            memset(&t175, 0, sizeof t175);
            GM_ST(uint8_t, ((uint8_t *)&t175 + 0), ((uint8_t)10ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&t175 + 8), t173);
            gm_t5si4verbkncp t176;
            gm_f_mk_expr_53qj7nd((void *)&t176, t172, &t175, GM_CONV(gm_cseahvg8v7p0vs, t174));
            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
            ((uint8_t *)&F.ret)[0] = 0;
            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.ret + 8), t176);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld22_1;
        }
    }
    {
        void * t177 = gm_l0;
        gm_toh0ootodhjue t178 = gm_l3;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t177) + 128), t178);
    }
    goto gm_ls179;
gm_ld22_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t180 = gm_l0;
        gm_toh0ootodhjue t181 = gm_l3;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t180) + 128), t181);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls179:;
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
inline __attribute__((aligned(4))) void gm_f_parse_postfix_ao4kstr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_parse_postfix_ao4kstr F;
    void * gm_l0; /* p */
    uint8_t gm_l1; /* allow_bang */
    uint8_t gm_l2; /* block_like */
    GM_STACK_CHECK(&F, 334u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t5asan7c3lidi gm_l4;
    void * t2 = gm_l0;
    uint8_t t3 = gm_f_starts_block_like_8e0988t(t2);
    gm_l2 = t3;
    {
        void * t4 = gm_l0;
        gm_f_parse_primary_1vvr4ji((void *)&gm_l4, (void *)NULL, cx, NULL, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t5) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l4) + 8), 96);
    }
    uint8_t t6 = gm_l2;
    if (t6) {
        gm_t5si4verbkncp t7 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t7);
        goto gm_fdone;
    }
    {
        void * t8 = gm_l0;
        uint8_t t9 = gm_l1;
        gm_t5si4verbkncp t10 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l3));
        gm_f_parse_postfix_ops_2p1csn3((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t8, &t10, t9);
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
__attribute__((aligned(4))) void gm_f_parse_postfix_ops_2p1csn3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2) {
    struct gm_fr_parse_postfix_ops_2p1csn3 F;
    void * gm_l0; /* p */
    uint8_t gm_l2; /* allow_bang */
    uint32_t gm_l4; /* links */
    uint32_t gm_l5; /* start */
    gm_t3fcbuehh3bs2 gm_l6; /* k */
    gm_th2lqbo77pvsc gm_l7; /* args */
    GM_STACK_CHECK(&F, 1887u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    uint8_t gm_l8;
    uint8_t gm_l9;
    gm_t5asan7c3lidi gm_l10;
    gm_thk954m1ol1ig gm_l11;
    gm_t5asan7c3lidi gm_l12;
    gm_t5asan7c3lidi gm_l13;
    {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)a1), 96);
    }
    gm_l4 = ((uint32_t)0ULL);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                uint32_t t14 = GM_LD(uint32_t, ((((uint8_t *)&F.l3) + 80) + 4));
                gm_l5 = t14;
                {
                    void * t15 = gm_l0;
                    gm_f_kind_k239kpg((void *)&gm_l6, t15);
                }
                {
                    gm_t9qkh0rsooc8d t16;
                    GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)45ULL));
                    gm_t9qkh0rsooc8d t17;
                    GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)47ULL));
                    gm_t9qkh0rsooc8d t18;
                    GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)62ULL));
                    gm_t9qkh0rsooc8d t19;
                    GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)64ULL));
                    gm_t9qkh0rsooc8d t20;
                    GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)59ULL));
                    gm_t3fcbuehh3bs2 t21;
                    GM_ST(uint8_t, (uint8_t *)&t21 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t21 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t21 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t21 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t21 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t21 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t21 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t21 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t21 + 8), t16);
                    gm_t3fcbuehh3bs2 t22;
                    GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t22 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t22 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t22 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t22 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t22 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t22 + 8), t17);
                    gm_t3fcbuehh3bs2 t23;
                    GM_ST(uint8_t, (uint8_t *)&t23 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t23 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t23 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t23 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t23 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t23 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t23 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t23 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t23 + 8), t18);
                    gm_t3fcbuehh3bs2 t24;
                    GM_ST(uint8_t, (uint8_t *)&t24 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t24 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t24 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t24 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t24 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t24 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t24 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t24 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t24 + 8), t19);
                    gm_t3fcbuehh3bs2 t25;
                    GM_ST(uint8_t, (uint8_t *)&t25 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t25 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t25 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t25 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t25 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t25 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t25 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t25 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t25 + 8), t20);
                    gm_tak1k6bk5qcen t26;
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t26 + 0), t21);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t26 + 32), t22);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t26 + 64), t23);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t26 + 96), t24);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t26 + 128), t25);
                    gm_t3fcbuehh3bs2 t27 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l6));
                    uint8_t t28 = 0;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t26) + 0, ((uint8_t *)&t27))) t28 = 1;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t26) + 32, ((uint8_t *)&t27))) t28 = 1;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t26) + 64, ((uint8_t *)&t27))) t28 = 1;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t26) + 96, ((uint8_t *)&t27))) t28 = 1;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t26) + 128, ((uint8_t *)&t27))) t28 = 1;
                    uint8_t t29 = (uint8_t)(t28);
                    if (t29) {
                        gm_l8 = ((uint8_t)1);
                    } else {
                        uint8_t t30 = gm_l2;
                        if (t30) {
                            gm_t9qkh0rsooc8d t31;
                            GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)46ULL));
                            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)8ULL));
                            if (t33) {
                                gm_t9qkh0rsooc8d t34 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l6) + 8));
                                t33 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t34), ((uint8_t *)&t31));
                            }
                            uint8_t t35 = (uint8_t)(t33);
                            gm_t3fcbuehh3bs2 t36 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l6));
                            gm_t3fcbuehh3bs2 t37;
                            GM_ST(uint8_t, (uint8_t *)&t37 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t37 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t37 + 4, 0);
                            GM_ST(uint8_t, (uint8_t *)&t37 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t37 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t37 + 12, 0);
                            GM_ST(uint64_t, (uint8_t *)&t37 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t37 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)8ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t37 + 8), t31);
                            gm_l9 = t35;
                        } else {
                            gm_l9 = ((uint8_t)0);
                        }
                        uint8_t t38 = gm_l9;
                        gm_l8 = t38;
                    }
                }
                uint8_t t39 = gm_l8;
                if (t39) {
                    uint32_t t40 = gm_l4;
                    uint32_t r41; bool o42 = __builtin_add_overflow(t40, ((uint32_t)1ULL), &r41);
                    if (o42) gm_trap("integer overflow in `+`", gm_src0dtioet3p4f6, 363, 13);
                    uint32_t t43 = r41;
                    gm_l4 = t43;
                    uint32_t t44 = gm_l4;
                    uint8_t t45 = (t44 > ((uint32_t)100000ULL));
                    if (t45) {
                        void * t46 = gm_l0;
                        void * t47 = gm_l0;
                        gm_tl874t2atnlh3 t48 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t47));
                        gm_t88rcucg1b7uk t49;
                        GM_ST(uint32_t, ((uint8_t *)&t49 + 0), ((uint32_t)100000ULL));
                        gm_b16_8 t50 = gm_f_format_o5o20fv((void *)NULL, cx, NULL, t49);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&t50));
                        gm_b0_1 t52 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t46, t48, t51);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                }
                {
                    {
                        uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                        uint8_t t54 = (uint8_t)(t53 == ((uint8_t)8ULL));
                        if (!t54) {
                            goto gm_lb5;
                        }
                        uint8_t t55 = GM_LD(uint8_t, ((((uint8_t *)&gm_l6) + 8) + 0));
                        uint8_t t56 = (uint8_t)(t55 == ((uint8_t)45ULL));
                        if (!t56) {
                            goto gm_lb5;
                        }
                        uint8_t t57 = gm_l2;
                        uint8_t t58 = (uint8_t)!t57;
                        if (!t58) {
                            goto gm_lb5;
                        }
                        goto gm_lb1;
                    }
gm_lb5:;
                    {
                        uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                        uint8_t t60 = (uint8_t)(t59 == ((uint8_t)8ULL));
                        if (!t60) {
                            goto gm_lb6;
                        }
                        uint8_t t61 = GM_LD(uint8_t, ((((uint8_t *)&gm_l6) + 8) + 0));
                        uint8_t t62 = (uint8_t)(t61 == ((uint8_t)45ULL));
                        if (!t62) {
                            goto gm_lb6;
                        }
                        {
                            void * t63 = gm_l0;
                            gm_tm4pc0emhrv1g t64;
                            gm_f_bump_q2i40re((void *)&t64, t63);
                        }
                        {
                            void * t65 = gm_l0;
                            void * t66 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l3)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t67 = gm_l0;
                            uint32_t t68 = gm_l5;
                            gm_tgred596vnmpr t69;
                            memset(&t69, 0, sizeof t69);
                            GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)15ULL));
                            GM_ST(void *, ((uint8_t *)&t69 + 8), t66);
                            gm_tl874t2atnlh3 t70 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t67, t68));
                            gm_f_mk_expr_53qj7nd((void *)&F.l3, t65, &t69, GM_CONV(gm_cseahvg8v7p0vs, t70));
                        }
                        goto gm_lb4;
                    }
gm_lb6:;
                    {
                        uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                        uint8_t t72 = (uint8_t)(t71 == ((uint8_t)8ULL));
                        if (!t72) {
                            goto gm_lb7;
                        }
                        uint8_t t73 = GM_LD(uint8_t, ((((uint8_t *)&gm_l6) + 8) + 0));
                        uint8_t t74 = (uint8_t)(t73 == ((uint8_t)46ULL));
                        if (!t74) {
                            goto gm_lb7;
                        }
                        uint8_t t75 = gm_l2;
                        if (!t75) {
                            goto gm_lb7;
                        }
                        {
                            void * t76 = gm_l0;
                            gm_t5si4verbkncp t77 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l3));
                            gm_f_parse_bang_irmkots((void *)&gm_l10, (void *)NULL, cx, NULL, t76, &t77);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t78 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                        if (t78) {
                        } else {
                            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l10) + 8), 96);
                        }
                        goto gm_lb4;
                    }
gm_lb7:;
                    {
                        uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                        uint8_t t80 = (uint8_t)(t79 == ((uint8_t)8ULL));
                        if (!t80) {
                            goto gm_lb8;
                        }
                        uint8_t t81 = GM_LD(uint8_t, ((((uint8_t *)&gm_l6) + 8) + 0));
                        uint8_t t82 = (uint8_t)(t81 == ((uint8_t)47ULL));
                        if (!t82) {
                            goto gm_lb8;
                        }
                        {
                            void * t83 = gm_l0;
                            gm_tm4pc0emhrv1g t84;
                            gm_f_bump_q2i40re((void *)&t84, t83);
                        }
                        {
                            void * t85 = gm_l0;
                            void * t86 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l3)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t87 = gm_l0;
                            uint32_t t88 = gm_l5;
                            gm_tgred596vnmpr t89;
                            memset(&t89, 0, sizeof t89);
                            GM_ST(uint8_t, ((uint8_t *)&t89 + 0), ((uint8_t)17ULL));
                            GM_ST(void *, ((uint8_t *)&t89 + 8), t86);
                            gm_tl874t2atnlh3 t90 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t87, t88));
                            gm_f_mk_expr_53qj7nd((void *)&F.l3, t85, &t89, GM_CONV(gm_cseahvg8v7p0vs, t90));
                        }
                        goto gm_lb4;
                    }
gm_lb8:;
                    {
                        uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                        uint8_t t92 = (uint8_t)(t91 == ((uint8_t)8ULL));
                        if (!t92) {
                            goto gm_lb9;
                        }
                        uint8_t t93 = GM_LD(uint8_t, ((((uint8_t *)&gm_l6) + 8) + 0));
                        uint8_t t94 = (uint8_t)(t93 == ((uint8_t)62ULL));
                        if (!t94) {
                            goto gm_lb9;
                        }
                        {
                            void * t95 = gm_l0;
                            gm_f_parse_call_args_32e205h((void *)&gm_l11, (void *)NULL, cx, NULL, t95);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t96 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
                        if (t96) {
                        } else {
                            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l7), (((uint8_t *)&gm_l11) + 8), 24);
                        }
                        {
                            void * t97 = gm_l0;
                            void * t98 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l3)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
                            uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 16));
                            gm_tlljg61a2ctgq t101;
                            GM_ST(uint8_t, (uint8_t *)&t101 + 25, 0);
                            GM_ST(uint16_t, (uint8_t *)&t101 + 26, 0);
                            GM_ST(uint32_t, (uint8_t *)&t101 + 28, 0);
                            GM_ST(void *, ((uint8_t *)&t101 + 0), t98);
                            GM_ST(gm_b16_8, ((uint8_t *)&t101 + 8), t99);
                            GM_ST(uint8_t, ((uint8_t *)&t101 + 24), t100);
                            void * t102 = gm_l0;
                            uint32_t t103 = gm_l5;
                            gm_tgred596vnmpr t104;
                            memset(&t104, 0, sizeof t104);
                            GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)18ULL));
                            GM_ST(gm_tlljg61a2ctgq, ((uint8_t *)&t104 + 8), t101);
                            gm_tl874t2atnlh3 t105 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t102, t103));
                            gm_f_mk_expr_53qj7nd((void *)&F.l3, t97, &t104, GM_CONV(gm_cseahvg8v7p0vs, t105));
                        }
                        goto gm_lb4;
                    }
gm_lb9:;
                    {
                        uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                        uint8_t t107 = (uint8_t)(t106 == ((uint8_t)8ULL));
                        if (!t107) {
                            goto gm_lb10;
                        }
                        uint8_t t108 = GM_LD(uint8_t, ((((uint8_t *)&gm_l6) + 8) + 0));
                        uint8_t t109 = (uint8_t)(t108 == ((uint8_t)64ULL));
                        if (!t109) {
                            goto gm_lb10;
                        }
                        {
                            void * t110 = gm_l0;
                            gm_t5si4verbkncp t111 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l3));
                            gm_f_parse_subscript_1hujuhl((void *)&gm_l12, (void *)NULL, cx, NULL, t110, &t111);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t112 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
                        if (t112) {
                        } else {
                            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l12) + 8), 96);
                        }
                        goto gm_lb4;
                    }
gm_lb10:;
                    {
                        uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                        uint8_t t114 = (uint8_t)(t113 == ((uint8_t)8ULL));
                        if (!t114) {
                            goto gm_lb11;
                        }
                        uint8_t t115 = GM_LD(uint8_t, ((((uint8_t *)&gm_l6) + 8) + 0));
                        uint8_t t116 = (uint8_t)(t115 == ((uint8_t)59ULL));
                        if (!t116) {
                            goto gm_lb11;
                        }
                        {
                            void * t117 = gm_l0;
                            gm_t5si4verbkncp t118 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l3));
                            gm_f_parse_dot_suffix_1fk204i((void *)&gm_l13, (void *)NULL, cx, NULL, t117, &t118);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t119 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
                        if (t119) {
                        } else {
                            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l13) + 8), 96);
                        }
                        goto gm_lb4;
                    }
gm_lb11:;
                    {
                        goto gm_lb1;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 368, 9);
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        gm_t5si4verbkncp t120 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t120);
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
inline __attribute__((aligned(4))) void gm_f_parse_prefix_671fi6d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_prefix_671fi6d F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* op */
    uint32_t gm_l2; /* start */
    GM_STACK_CHECK(&F, 500u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_taari1s0m51a7 gm_l4;
    gm_t9qkh0rsooc8d gm_l5;
    gm_t5asan7c3lidi gm_l6;
    {
        {
            void * t4 = gm_l0;
            gm_t3fcbuehh3bs2 t5;
            gm_f_kind_k239kpg((void *)&t5, t4);
            gm_taari1s0m51a7 t6 = gm_f_prefix_op_japctlh(&t5);
            gm_l4 = t6;
        }
        uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l4))[1] != 0);
        if (t7) {
            gm_t9qkh0rsooc8d t8 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l4));
            gm_l1 = t8;
        } else {
            void * t9 = gm_l0;
            gm_f_parse_postfix_ao4kstr((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t9, ((uint8_t)1));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
        }
        void * t10 = gm_l0;
        uint32_t t11 = gm_f_lo_fp82gt4(t10);
        gm_l2 = t11;
        {
            void * t12 = gm_l0;
            gm_tm4pc0emhrv1g t13;
            gm_f_bump_q2i40re((void *)&t13, t12);
        }
        void * t14 = gm_l0;
        gm_t9qkh0rsooc8d t15 = gm_f_enter_5bf793b((void *)NULL, cx, NULL, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t15;
        uint8_t t16 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
        if (t16) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t17 = gm_l0;
            gm_f_parse_prefix_671fi6d((void *)&gm_l6, (void *)NULL, cx, NULL, t17);
            if (gm_unw.kind) {
                goto gm_ld3_1;
            }
        }
        uint8_t t18 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
        if (t18) {
        } else {
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l6) + 8), 96);
        }
        {
            void * t19 = gm_l0;
            gm_t9qkh0rsooc8d t20 = gm_l1;
            void * t21 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l3)));
            if (gm_unw.kind) {
                goto gm_ld3_1;
            }
            gm_t8ghgl2jj0qha t22;
            GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t22 + 0), t20);
            GM_ST(void *, ((uint8_t *)&t22 + 8), t21);
            void * t23 = gm_l0;
            uint32_t t24 = gm_l2;
            gm_tgred596vnmpr t25;
            memset(&t25, 0, sizeof t25);
            GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)12ULL));
            GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t25 + 8), t22);
            gm_tl874t2atnlh3 t26 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t23, t24));
            gm_t5si4verbkncp t27;
            gm_f_mk_expr_53qj7nd((void *)&t27, t19, &t25, GM_CONV(gm_cseahvg8v7p0vs, t26));
            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
            ((uint8_t *)&F.ret)[0] = 0;
            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.ret + 8), t27);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld3_1;
        }
    }
    {
        void * t28 = gm_l0;
        gm_f_leave_rb20u32(t28);
    }
    goto gm_ls29;
gm_ld3_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t30 = gm_l0;
        gm_f_leave_rb20u32(t30);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls29:;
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
__attribute__((aligned(4))) void gm_f_parse_primary_1vvr4ji(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_primary_1vvr4ji F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
    gm_t3fcbuehh3bs2 gm_l2; /* k */
    gm_t08olq97rscn3 gm_l3; /* label */
    gm_t08olq97rscn3 gm_l4; /* id */
    void * gm_l5; /* l */
    void * gm_l6; /* l */
    gm_tibupt4dmcqai gm_l7; /* l */
    gm_b16_8 gm_l8; /* name */
    gm_t08olq97rscn3 gm_l9; /* name */
    GM_STACK_CHECK(&F, 4882u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l10;
    gm_t4jn8fl3lmk5k gm_l11;
    gm_t9qkh0rsooc8d gm_l12;
    gm_t9qkh0rsooc8d gm_l13;
    gm_t9qkh0rsooc8d gm_l14;
    uint8_t gm_l15;
    gm_t5asan7c3lidi gm_l16;
    uint8_t gm_l17;
    gm_t3fcbuehh3bs2 gm_l18;
    uint8_t gm_l19;
    gm_t3fcbuehh3bs2 gm_l20;
    gm_t4jn8fl3lmk5k gm_l21;
    gm_t9qkh0rsooc8d gm_l22;
    gm_t9qkh0rsooc8d gm_l23;
    gm_t9qkh0rsooc8d gm_l24;
    gm_t9qkh0rsooc8d gm_l25;
    gm_t9qkh0rsooc8d gm_l26;
    {
        void * t64 = gm_l0;
        gm_tl874t2atnlh3 t65 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t64));
        gm_l1 = t65;
        void * t66 = gm_l0;
        gm_f_kind_k239kpg((void *)&gm_l2, t66);
        {
            {
                {
                    {
                        uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                        uint8_t t68 = (uint8_t)(t67 == ((uint8_t)0ULL));
                        if (!t68) {
                            goto gm_lb4;
                        }
                        gm_l10 = ((uint8_t)1);
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        gm_l10 = ((uint8_t)0);
                        goto gm_lb3;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 550, 8);
                }
gm_lb3:;
                uint8_t t69 = gm_l10;
                if (!t69) {
                    goto gm_lb2;
                }
                void * t70 = gm_l0;
                gm_t9qkh0rsooc8d t71;
                GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)56ULL));
                uint8_t t72 = gm_f_nth_is_3fgqmcb(t70, ((uint64_t)1ULL), t71);
                if (!t72) {
                    goto gm_lb2;
                }
                {
                    void * t73 = gm_l0;
                    gm_t3fcbuehh3bs2 t74;
                    gm_f_nth_c0r2nvs((void *)&t74, t73, ((uint64_t)2ULL));
                    gm_t9qkh0rsooc8d t75;
                    GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)31ULL));
                    gm_t9qkh0rsooc8d t76;
                    GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)12ULL));
                    gm_t9qkh0rsooc8d t77;
                    GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)30ULL));
                    gm_t3fcbuehh3bs2 t78;
                    GM_ST(uint8_t, (uint8_t *)&t78 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t78 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t78 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t78 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t78 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t78 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t78 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t78 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)2ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t78 + 8), t75);
                    gm_t3fcbuehh3bs2 t79;
                    GM_ST(uint8_t, (uint8_t *)&t79 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t79 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t79 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t79 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t79 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t79 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t79 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t79 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)2ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t79 + 8), t76);
                    gm_t3fcbuehh3bs2 t80;
                    GM_ST(uint8_t, (uint8_t *)&t80 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t80 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t80 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t80 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t80 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t80 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t80 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t80 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)2ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t80 + 8), t77);
                    gm_t41cj6gvba3r8 t81;
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t81 + 0), t78);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t81 + 32), t79);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t81 + 64), t80);
                    uint8_t t82 = 0;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t81) + 0, ((uint8_t *)&t74))) t82 = 1;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t81) + 32, ((uint8_t *)&t74))) t82 = 1;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t81) + 64, ((uint8_t *)&t74))) t82 = 1;
                    uint8_t t83 = (uint8_t)(t82);
                    if (!t83) {
                        goto gm_lb2;
                    }
                }
                {
                    void * t84 = gm_l0;
                    gm_b16_8 t85;
                    GM_ST(void *, (uint8_t *)&t85, (void *)(gm_so7em1q8clnib));
                    GM_ST(uintptr_t, (uint8_t *)&t85 + 8, (uintptr_t)(7));
                    gm_f_parse_ident_n2c6b75((void *)&gm_l11, (void *)NULL, cx, NULL, t84, t85);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t86 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
                if (t86) {
                } else {
                    memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                    ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&gm_l3), (((uint8_t *)&gm_l11) + 8), 32);
                }
                {
                    void * t87 = gm_l0;
                    gm_tm4pc0emhrv1g t88;
                    gm_f_bump_q2i40re((void *)&t88, t87);
                }
                void * t89 = gm_l0;
                gm_t9qkh0rsooc8d t90;
                GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)30ULL));
                uint8_t t91 = gm_f_at_kw_p0r3sr9(t89, t90);
                if (t91) {
                    void * t92 = gm_l0;
                    gm_b16_8 t93;
                    GM_ST(void *, (uint8_t *)&t93, (void *)(gm_sruepcqtlt6q4));
                    GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(14));
                    gm_t9qkh0rsooc8d t94 = gm_f_deny_in_head_06d9o22((void *)NULL, cx, NULL, t92, t93);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l12 = t94;
                    uint8_t t95 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
                    if (t95) {
                    } else {
                        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    {
                        void * t96 = gm_l0;
                        gm_t08olq97rscn3 t97 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l3));
                        gm_t1s75i08qtptd t98;
                        GM_ST(uint8_t, (uint8_t *)&t98 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&t98 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&t98 + 36, 0);
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t98), t97);
                        ((uint8_t *)&t98)[32] = 1;
                        gm_f_while_expr_9jutp78((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t96, &t98);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
                void * t99 = gm_l0;
                gm_t9qkh0rsooc8d t100;
                GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)31ULL));
                uint8_t t101 = gm_f_at_kw_p0r3sr9(t99, t100);
                if (t101) {
                    void * t102 = gm_l0;
                    gm_b16_8 t103;
                    GM_ST(void *, (uint8_t *)&t103, (void *)(gm_s1llcn0p4qesk));
                    GM_ST(uintptr_t, (uint8_t *)&t103 + 8, (uintptr_t)(19));
                    gm_t9qkh0rsooc8d t104 = gm_f_deny_in_head_06d9o22((void *)NULL, cx, NULL, t102, t103);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l13 = t104;
                    uint8_t t105 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
                    if (t105) {
                    } else {
                        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    {
                        void * t106 = gm_l0;
                        gm_t08olq97rscn3 t107 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l3));
                        gm_t1s75i08qtptd t108;
                        GM_ST(uint8_t, (uint8_t *)&t108 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&t108 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&t108 + 36, 0);
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t108), t107);
                        ((uint8_t *)&t108)[32] = 1;
                        gm_f_parse_with_hlmj8pt((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t106, &t108);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
                void * t109 = gm_l0;
                gm_b16_8 t110;
                GM_ST(void *, (uint8_t *)&t110, (void *)(gm_sqm6u7rqmi1il));
                GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(18));
                gm_t9qkh0rsooc8d t111 = gm_f_deny_in_head_06d9o22((void *)NULL, cx, NULL, t109, t110);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l14 = t111;
                uint8_t t112 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
                if (t112) {
                } else {
                    memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                    ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    void * t113 = gm_l0;
                    gm_t08olq97rscn3 t114 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l3));
                    gm_t1s75i08qtptd t115;
                    GM_ST(uint8_t, (uint8_t *)&t115 + 33, 0);
                    GM_ST(uint16_t, (uint8_t *)&t115 + 34, 0);
                    GM_ST(uint32_t, (uint8_t *)&t115 + 36, 0);
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t115), t114);
                    ((uint8_t *)&t115)[32] = 1;
                    gm_f_parse_for_q8vk3da((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t113, &t115);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        {
            {
                {
                    {
                        uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                        uint8_t t117 = (uint8_t)(t116 == ((uint8_t)2ULL));
                        if (!t117) {
                            goto gm_lb9;
                        }
                        gm_l15 = ((uint8_t)1);
                        goto gm_lb8;
                    }
gm_lb9:;
                    {
                        gm_l15 = ((uint8_t)0);
                        goto gm_lb8;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 564, 8);
                }
gm_lb8:;
                uint8_t t118 = gm_l15;
                if (!t118) {
                    goto gm_lb7;
                }
                {
                    gm_t9qkh0rsooc8d t119;
                    GM_ST(uint8_t, ((uint8_t *)&t119 + 0), ((uint8_t)25ULL));
                    gm_t9qkh0rsooc8d t120;
                    GM_ST(uint8_t, ((uint8_t *)&t120 + 0), ((uint8_t)10ULL));
                    gm_t9qkh0rsooc8d t121;
                    GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)19ULL));
                    gm_t3fcbuehh3bs2 t122;
                    GM_ST(uint8_t, (uint8_t *)&t122 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t122 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t122 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t122 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t122 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t122 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t122 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t122 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)2ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t122 + 8), t119);
                    gm_t3fcbuehh3bs2 t123;
                    GM_ST(uint8_t, (uint8_t *)&t123 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t123 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t123 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t123 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t123 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t123 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t123 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t123 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)2ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t123 + 8), t120);
                    gm_t3fcbuehh3bs2 t124;
                    GM_ST(uint8_t, (uint8_t *)&t124 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t124 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t124 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t124 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t124 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t124 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t124 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t124 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)2ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t124 + 8), t121);
                    gm_t41cj6gvba3r8 t125;
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t125 + 0), t122);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t125 + 32), t123);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t125 + 64), t124);
                    gm_t3fcbuehh3bs2 t126 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l2));
                    uint8_t t127 = 0;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t125) + 0, ((uint8_t *)&t126))) t127 = 1;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t125) + 32, ((uint8_t *)&t126))) t127 = 1;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t125) + 64, ((uint8_t *)&t126))) t127 = 1;
                    uint8_t t128 = (uint8_t)(!t127);
                    if (!t128) {
                        goto gm_lb7;
                    }
                }
                void * t129 = gm_l0;
                uint8_t t130 = gm_f_at_reported_kw_name_it872te(t129);
                if (!t130) {
                    goto gm_lb7;
                }
                {
                    void * t131 = gm_l0;
                    gm_f_bump_reported_kw_name_gs5eq1i((void *)&gm_l4, t131);
                }
                {
                    void * t132 = gm_l0;
                    gm_t08olq97rscn3 t133 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l4));
                    gm_tl874t2atnlh3 t134 = gm_l1;
                    gm_tgred596vnmpr t135;
                    memset(&t135, 0, sizeof t135);
                    GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)6ULL));
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t135 + 8), t133);
                    gm_t5si4verbkncp t136;
                    gm_f_mk_expr_53qj7nd((void *)&t136, t132, &t135, GM_CONV(gm_cseahvg8v7p0vs, t134));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                    GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t136);
                    goto gm_fdone;
                }
            }
gm_lb7:;
        }
gm_lb6:;
        {
            {
                {
                    uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t138 = (uint8_t)(t137 == ((uint8_t)3ULL));
                    if (!t138) {
                        goto gm_lb12;
                    }
                    void * t139 = GM_LD(void *, (((uint8_t *)&gm_l2) + 8));
                    gm_l5 = t139;
                    {
                        void * t140 = gm_l0;
                        gm_tm4pc0emhrv1g t141;
                        gm_f_bump_q2i40re((void *)&t141, t140);
                    }
                    {
                        void * t142 = gm_l0;
                        void * t143 = gm_l5;
                        gm_tl874t2atnlh3 t144 = gm_l1;
                        gm_tgred596vnmpr t145;
                        memset(&t145, 0, sizeof t145);
                        GM_ST(uint8_t, ((uint8_t *)&t145 + 0), ((uint8_t)0ULL));
                        GM_ST(void *, ((uint8_t *)&t145 + 8), t143);
                        gm_t5si4verbkncp t146;
                        gm_f_mk_expr_53qj7nd((void *)&t146, t142, &t145, GM_CONV(gm_cseahvg8v7p0vs, t144));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t146);
                        goto gm_fdone;
                    }
                }
gm_lb12:;
                {
                    uint8_t t147 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t148 = (uint8_t)(t147 == ((uint8_t)4ULL));
                    if (!t148) {
                        goto gm_lb13;
                    }
                    void * t149 = GM_LD(void *, (((uint8_t *)&gm_l2) + 8));
                    gm_l6 = t149;
                    {
                        void * t150 = gm_l0;
                        gm_tm4pc0emhrv1g t151;
                        gm_f_bump_q2i40re((void *)&t151, t150);
                    }
                    {
                        void * t152 = gm_l0;
                        void * t153 = gm_l6;
                        gm_tl874t2atnlh3 t154 = gm_l1;
                        gm_tgred596vnmpr t155;
                        memset(&t155, 0, sizeof t155);
                        GM_ST(uint8_t, ((uint8_t *)&t155 + 0), ((uint8_t)1ULL));
                        GM_ST(void *, ((uint8_t *)&t155 + 8), t153);
                        gm_t5si4verbkncp t156;
                        gm_f_mk_expr_53qj7nd((void *)&t156, t152, &t155, GM_CONV(gm_cseahvg8v7p0vs, t154));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t156);
                        goto gm_fdone;
                    }
                }
gm_lb13:;
                {
                    uint8_t t157 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t158 = (uint8_t)(t157 == ((uint8_t)5ULL));
                    if (!t158) {
                        goto gm_lb14;
                    }
                    {
                        memmove(((uint8_t *)&gm_l7), (((uint8_t *)&gm_l2) + 8), 24);
                    }
                    {
                        void * t159 = gm_l0;
                        gm_tm4pc0emhrv1g t160;
                        gm_f_bump_q2i40re((void *)&t160, t159);
                    }
                    {
                        void * t161 = gm_l0;
                        gm_tibupt4dmcqai t162 = GM_LD(gm_tibupt4dmcqai, ((uint8_t *)&gm_l7));
                        gm_tl874t2atnlh3 t163 = gm_l1;
                        gm_tgred596vnmpr t164;
                        memset(&t164, 0, sizeof t164);
                        GM_ST(uint8_t, ((uint8_t *)&t164 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_tibupt4dmcqai, ((uint8_t *)&t164 + 8), t162);
                        gm_t5si4verbkncp t165;
                        gm_f_mk_expr_53qj7nd((void *)&t165, t161, &t164, GM_CONV(gm_cseahvg8v7p0vs, t163));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t165);
                        goto gm_fdone;
                    }
                }
gm_lb14:;
                {
                    {
                        {
                            uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t167 = (uint8_t)(t166 == ((uint8_t)2ULL));
                            if (!t167) {
                                goto gm_lb17;
                            }
                            uint8_t t168 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                            uint8_t t169 = (uint8_t)(t168 == ((uint8_t)25ULL));
                            if (!t169) {
                                goto gm_lb17;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        {
                            uint8_t t170 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t171 = (uint8_t)(t170 == ((uint8_t)2ULL));
                            if (!t171) {
                                goto gm_lb18;
                            }
                            uint8_t t172 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                            uint8_t t173 = (uint8_t)(t172 == ((uint8_t)10ULL));
                            if (!t173) {
                                goto gm_lb18;
                            }
                            goto gm_lb16;
                        }
gm_lb18:;
                        goto gm_lb15;
                    }
gm_lb16:;
                    {
                        void * t174 = gm_l0;
                        gm_tm4pc0emhrv1g t175;
                        gm_f_bump_q2i40re((void *)&t175, t174);
                    }
                    {
                        void * t176 = gm_l0;
                        gm_t9qkh0rsooc8d t177;
                        GM_ST(uint8_t, ((uint8_t *)&t177 + 0), ((uint8_t)25ULL));
                        uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                        uint8_t t179 = (uint8_t)(t178 == ((uint8_t)2ULL));
                        if (t179) {
                            gm_t9qkh0rsooc8d t180 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l2) + 8));
                            t179 = (uint8_t)gm_eq2ceic3f8rp(((uint8_t *)&t180), ((uint8_t *)&t177));
                        }
                        uint8_t t181 = (uint8_t)(t179);
                        gm_tl874t2atnlh3 t182 = gm_l1;
                        gm_t3fcbuehh3bs2 t183 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l2));
                        gm_t3fcbuehh3bs2 t184;
                        GM_ST(uint8_t, (uint8_t *)&t184 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t184 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t184 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&t184 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t184 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&t184 + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&t184 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&t184 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t184 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t184 + 8), t177);
                        gm_tgred596vnmpr t185;
                        memset(&t185, 0, sizeof t185);
                        GM_ST(uint8_t, ((uint8_t *)&t185 + 0), ((uint8_t)3ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t185 + 8), t181);
                        gm_t5si4verbkncp t186;
                        gm_f_mk_expr_53qj7nd((void *)&t186, t176, &t185, GM_CONV(gm_cseahvg8v7p0vs, t182));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t186);
                        goto gm_fdone;
                    }
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t187 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t188 = (uint8_t)(t187 == ((uint8_t)2ULL));
                    if (!t188) {
                        goto gm_lb19;
                    }
                    uint8_t t189 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                    uint8_t t190 = (uint8_t)(t189 == ((uint8_t)19ULL));
                    if (!t190) {
                        goto gm_lb19;
                    }
                    {
                        void * t191 = gm_l0;
                        gm_tm4pc0emhrv1g t192;
                        gm_f_bump_q2i40re((void *)&t192, t191);
                    }
                    {
                        void * t193 = gm_l0;
                        gm_tl874t2atnlh3 t194 = gm_l1;
                        gm_tgred596vnmpr t195;
                        memset(&t195, 0, sizeof t195);
                        GM_ST(uint8_t, ((uint8_t *)&t195 + 0), ((uint8_t)4ULL));
                        gm_t5si4verbkncp t196;
                        gm_f_mk_expr_53qj7nd((void *)&t196, t193, &t195, GM_CONV(gm_cseahvg8v7p0vs, t194));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t196);
                        goto gm_fdone;
                    }
                }
gm_lb19:;
                {
                    uint8_t t197 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t198 = (uint8_t)(t197 == ((uint8_t)1ULL));
                    if (!t198) {
                        goto gm_lb20;
                    }
                    {
                        void * t199 = gm_l0;
                        gm_tm4pc0emhrv1g t200;
                        gm_f_bump_q2i40re((void *)&t200, t199);
                    }
                    {
                        void * t201 = gm_l0;
                        gm_tl874t2atnlh3 t202 = gm_l1;
                        gm_tgred596vnmpr t203;
                        memset(&t203, 0, sizeof t203);
                        GM_ST(uint8_t, ((uint8_t *)&t203 + 0), ((uint8_t)7ULL));
                        gm_t5si4verbkncp t204;
                        gm_f_mk_expr_53qj7nd((void *)&t204, t201, &t203, GM_CONV(gm_cseahvg8v7p0vs, t202));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t204);
                        goto gm_fdone;
                    }
                }
gm_lb20:;
                {
                    uint8_t t205 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t206 = (uint8_t)(t205 == ((uint8_t)8ULL));
                    if (!t206) {
                        goto gm_lb21;
                    }
                    uint8_t t207 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                    uint8_t t208 = (uint8_t)(t207 == ((uint8_t)53ULL));
                    if (!t208) {
                        goto gm_lb21;
                    }
                    {
                        void * t209 = gm_l0;
                        gm_tm4pc0emhrv1g t210;
                        gm_f_bump_q2i40re((void *)&t210, t209);
                    }
                    {
                        void * t211 = gm_l0;
                        gm_tl874t2atnlh3 t212 = gm_l1;
                        gm_tgred596vnmpr t213;
                        memset(&t213, 0, sizeof t213);
                        GM_ST(uint8_t, ((uint8_t *)&t213 + 0), ((uint8_t)5ULL));
                        gm_t5si4verbkncp t214;
                        gm_f_mk_expr_53qj7nd((void *)&t214, t211, &t213, GM_CONV(gm_cseahvg8v7p0vs, t212));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t214);
                        goto gm_fdone;
                    }
                }
gm_lb21:;
                {
                    uint8_t t215 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t216 = (uint8_t)(t215 == ((uint8_t)0ULL));
                    if (!t216) {
                        goto gm_lb22;
                    }
                    gm_b16_8 t217 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l2) + 8));
                    gm_l8 = t217;
                    {
                        {
                            gm_b16_8 t218 = gm_l8;
                            gm_b16_8 t219;
                            GM_ST(void *, (uint8_t *)&t219, (void *)(gm_st2dnokm1h0jd));
                            GM_ST(uintptr_t, (uint8_t *)&t219 + 8, (uintptr_t)(4));
                            uint8_t t220 = (gm_eq0iqiubfm7e(((uint8_t *)&t218), ((uint8_t *)&t219)));
                            if (!t220) {
                                goto gm_lb24;
                            }
                            void * t221 = gm_l0;
                            gm_t9qkh0rsooc8d t222;
                            GM_ST(uint8_t, ((uint8_t *)&t222 + 0), ((uint8_t)62ULL));
                            uint8_t t223 = gm_f_nth_is_3fgqmcb(t221, ((uint64_t)1ULL), t222);
                            if (!t223) {
                                goto gm_lb24;
                            }
                            void * t224 = gm_l0;
                            gm_f_parse_cont_type_ljmco4q((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t224);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
gm_lb24:;
                    }
gm_lb23:;
                    {
                        {
                            gm_b16_8 t225 = gm_l8;
                            gm_b16_8 t226;
                            GM_ST(void *, (uint8_t *)&t226, (void *)(gm_sic5vsema0r36));
                            GM_ST(uintptr_t, (uint8_t *)&t226 + 8, (uintptr_t)(7));
                            uint8_t t227 = (gm_eq0iqiubfm7e(((uint8_t *)&t225), ((uint8_t *)&t226)));
                            if (!t227) {
                                goto gm_lb26;
                            }
                            {
                                void * t228 = gm_l0;
                                gm_f_nth_c0r2nvs((void *)&gm_l18, t228, ((uint64_t)1ULL));
                            }
                            {
                                {
                                    uint8_t t229 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                                    uint8_t t230 = (uint8_t)(t229 == ((uint8_t)0ULL));
                                    if (!t230) {
                                        goto gm_lb28;
                                    }
                                    gm_l17 = ((uint8_t)1);
                                    goto gm_lb27;
                                }
gm_lb28:;
                                {
                                    gm_l17 = ((uint8_t)0);
                                    goto gm_lb27;
                                }
gm_lb29:;
                                gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 600, 38);
                            }
gm_lb27:;
                            uint8_t t231 = gm_l17;
                            if (!t231) {
                                goto gm_lb26;
                            }
                            {
                                void * t232 = gm_l0;
                                gm_f_parse_handler_lit_1nkojsu((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t232);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_fdone;
                            }
                        }
gm_lb26:;
                    }
gm_lb25:;
                    {
                        {
                            gm_b16_8 t233 = gm_l8;
                            gm_b16_8 t234;
                            GM_ST(void *, (uint8_t *)&t234, (void *)(gm_sv0fbf330lmcd));
                            GM_ST(uintptr_t, (uint8_t *)&t234 + 8, (uintptr_t)(7));
                            uint8_t t235 = (gm_eq0iqiubfm7e(((uint8_t *)&t233), ((uint8_t *)&t234)));
                            if (!t235) {
                                goto gm_lb31;
                            }
                            {
                                void * t236 = gm_l0;
                                gm_f_nth_c0r2nvs((void *)&gm_l20, t236, ((uint64_t)1ULL));
                            }
                            {
                                {
                                    uint8_t t237 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
                                    uint8_t t238 = (uint8_t)(t237 == ((uint8_t)5ULL));
                                    if (!t238) {
                                        goto gm_lb33;
                                    }
                                    gm_l19 = ((uint8_t)1);
                                    goto gm_lb32;
                                }
gm_lb33:;
                                {
                                    gm_l19 = ((uint8_t)0);
                                    goto gm_lb32;
                                }
gm_lb34:;
                                gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 601, 38);
                            }
gm_lb32:;
                            uint8_t t239 = gm_l19;
                            if (!t239) {
                                goto gm_lb31;
                            }
                            {
                                void * t240 = gm_l0;
                                gm_f_parse_foreign_l4091na((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t240);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_fdone;
                            }
                        }
gm_lb31:;
                    }
gm_lb30:;
                    {
                        void * t241 = gm_l0;
                        gm_tm4pc0emhrv1g t242;
                        gm_f_bump_q2i40re((void *)&t242, t241);
                    }
                    {
                        void * t243 = gm_l0;
                        gm_b16_8 t244 = gm_l8;
                        gm_tl874t2atnlh3 t245 = gm_l1;
                        gm_t08olq97rscn3 t246;
                        GM_ST(uint32_t, (uint8_t *)&t246 + 28, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t246 + 0), t244);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t246 + 16), t245);
                        gm_tl874t2atnlh3 t247 = gm_l1;
                        gm_tgred596vnmpr t248;
                        memset(&t248, 0, sizeof t248);
                        GM_ST(uint8_t, ((uint8_t *)&t248 + 0), ((uint8_t)6ULL));
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t248 + 8), t246);
                        gm_t5si4verbkncp t249;
                        gm_f_mk_expr_53qj7nd((void *)&t249, t243, &t248, GM_CONV(gm_cseahvg8v7p0vs, t247));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t249);
                        goto gm_fdone;
                    }
                }
gm_lb22:;
            }
            {
                {
                    uint8_t t250 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t251 = (uint8_t)(t250 == ((uint8_t)8ULL));
                    if (!t251) {
                        goto gm_lb35;
                    }
                    uint8_t t252 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                    uint8_t t253 = (uint8_t)(t252 == ((uint8_t)62ULL));
                    if (!t253) {
                        goto gm_lb35;
                    }
                    void * t254 = gm_l0;
                    gm_t9qkh0rsooc8d t255;
                    GM_ST(uint8_t, ((uint8_t *)&t255 + 0), ((uint8_t)0ULL));
                    gm_f_parse_paren_sq1guoi((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t254, t255);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb35:;
                {
                    uint8_t t256 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t257 = (uint8_t)(t256 == ((uint8_t)8ULL));
                    if (!t257) {
                        goto gm_lb36;
                    }
                    uint8_t t258 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                    uint8_t t259 = (uint8_t)(t258 == ((uint8_t)59ULL));
                    if (!t259) {
                        goto gm_lb36;
                    }
                    {
                        void * t260 = gm_l0;
                        gm_tm4pc0emhrv1g t261;
                        gm_f_bump_q2i40re((void *)&t261, t260);
                    }
                    {
                        void * t262 = gm_l0;
                        gm_b16_8 t263;
                        GM_ST(void *, (uint8_t *)&t263, (void *)(gm_s541gi95epov5));
                        GM_ST(uintptr_t, (uint8_t *)&t263 + 8, (uintptr_t)(24));
                        gm_f_parse_ident_n2c6b75((void *)&gm_l21, (void *)NULL, cx, NULL, t262, t263);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t264 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
                    if (t264) {
                    } else {
                        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    {
                        memmove(((uint8_t *)&gm_l9), (((uint8_t *)&gm_l21) + 8), 32);
                    }
                    {
                        void * t265 = gm_l0;
                        gm_t08olq97rscn3 t266 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l9));
                        void * t267 = gm_l0;
                        uint32_t t268 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
                        gm_tgred596vnmpr t269;
                        memset(&t269, 0, sizeof t269);
                        GM_ST(uint8_t, ((uint8_t *)&t269 + 0), ((uint8_t)8ULL));
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t269 + 8), t266);
                        gm_tl874t2atnlh3 t270 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t267, t268));
                        gm_t5si4verbkncp t271;
                        gm_f_mk_expr_53qj7nd((void *)&t271, t265, &t269, GM_CONV(gm_cseahvg8v7p0vs, t270));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t271);
                        goto gm_fdone;
                    }
                }
gm_lb36:;
                {
                    {
                        {
                            uint8_t t272 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t273 = (uint8_t)(t272 == ((uint8_t)8ULL));
                            if (!t273) {
                                goto gm_lb39;
                            }
                            uint8_t t274 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                            uint8_t t275 = (uint8_t)(t274 == ((uint8_t)45ULL));
                            if (!t275) {
                                goto gm_lb39;
                            }
                            goto gm_lb38;
                        }
gm_lb39:;
                        {
                            uint8_t t276 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t277 = (uint8_t)(t276 == ((uint8_t)8ULL));
                            if (!t277) {
                                goto gm_lb40;
                            }
                            uint8_t t278 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                            uint8_t t279 = (uint8_t)(t278 == ((uint8_t)47ULL));
                            if (!t279) {
                                goto gm_lb40;
                            }
                            goto gm_lb38;
                        }
gm_lb40:;
                        {
                            uint8_t t280 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t281 = (uint8_t)(t280 == ((uint8_t)8ULL));
                            if (!t281) {
                                goto gm_lb41;
                            }
                            uint8_t t282 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                            uint8_t t283 = (uint8_t)(t282 == ((uint8_t)64ULL));
                            if (!t283) {
                                goto gm_lb41;
                            }
                            goto gm_lb38;
                        }
gm_lb41:;
                        goto gm_lb37;
                    }
gm_lb38:;
                    void * t284 = gm_l0;
                    gm_t9qkh0rsooc8d t285;
                    GM_ST(uint8_t, ((uint8_t *)&t285 + 0), ((uint8_t)0ULL));
                    gm_f_parse_type_prefix_kfrfcdd((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t284, t285);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb37:;
                {
                    uint8_t t286 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t287 = (uint8_t)(t286 == ((uint8_t)2ULL));
                    if (!t287) {
                        goto gm_lb42;
                    }
                    uint8_t t288 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                    uint8_t t289 = (uint8_t)(t288 == ((uint8_t)11ULL));
                    if (!t289) {
                        goto gm_lb42;
                    }
                    void * t290 = gm_l0;
                    gm_f_parse_fn_expr_c9357a4((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t290);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb42:;
            }
            {
                {
                    uint8_t t291 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t292 = (uint8_t)(t291 == ((uint8_t)2ULL));
                    if (!t292) {
                        goto gm_lb43;
                    }
                    uint8_t t293 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                    uint8_t t294 = (uint8_t)(t293 == ((uint8_t)24ULL));
                    if (!t294) {
                        goto gm_lb43;
                    }
                    void * t295 = gm_l0;
                    gm_f_parse_struct_lit_86pp62c((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t295);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb43:;
                {
                    uint8_t t296 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t297 = (uint8_t)(t296 == ((uint8_t)2ULL));
                    if (!t297) {
                        goto gm_lb44;
                    }
                    uint8_t t298 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                    uint8_t t299 = (uint8_t)(t298 == ((uint8_t)27ULL));
                    if (!t299) {
                        goto gm_lb44;
                    }
                    void * t300 = gm_l0;
                    gm_f_parse_untagged_union_6vrru2r((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t300);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb44:;
                {
                    uint8_t t301 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t302 = (uint8_t)(t301 == ((uint8_t)2ULL));
                    if (!t302) {
                        goto gm_lb45;
                    }
                    uint8_t t303 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                    uint8_t t304 = (uint8_t)(t303 == ((uint8_t)7ULL));
                    if (!t304) {
                        goto gm_lb45;
                    }
                    void * t305 = gm_l0;
                    gm_f_parse_enum_lit_mkbb9c6((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t305);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb45:;
                {
                    uint8_t t306 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t307 = (uint8_t)(t306 == ((uint8_t)2ULL));
                    if (!t307) {
                        goto gm_lb46;
                    }
                    uint8_t t308 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                    uint8_t t309 = (uint8_t)(t308 == ((uint8_t)30ULL));
                    if (!t309) {
                        goto gm_lb46;
                    }
                    void * t310 = gm_l0;
                    gm_b16_8 t311;
                    GM_ST(void *, (uint8_t *)&t311, (void *)(gm_sruepcqtlt6q4));
                    GM_ST(uintptr_t, (uint8_t *)&t311 + 8, (uintptr_t)(14));
                    gm_t9qkh0rsooc8d t312 = gm_f_deny_in_head_06d9o22((void *)NULL, cx, NULL, t310, t311);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t312;
                    uint8_t t313 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                    if (t313) {
                    } else {
                        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    {
                        void * t314 = gm_l0;
                        gm_t1s75i08qtptd t315;
                        memset(&t315, 0, sizeof t315);
                        gm_f_while_expr_9jutp78((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t314, &t315);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb46:;
                {
                    uint8_t t316 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t317 = (uint8_t)(t316 == ((uint8_t)8ULL));
                    if (!t317) {
                        goto gm_lb47;
                    }
                    uint8_t t318 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                    uint8_t t319 = (uint8_t)(t318 == ((uint8_t)66ULL));
                    if (!t319) {
                        goto gm_lb47;
                    }
                    void * t320 = gm_l0;
                    gm_f_parse_block_expr_0j6b78q((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t320);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb47:;
                {
                    uint8_t t321 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t322 = (uint8_t)(t321 == ((uint8_t)2ULL));
                    if (!t322) {
                        goto gm_lb48;
                    }
                    uint8_t t323 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                    uint8_t t324 = (uint8_t)(t323 == ((uint8_t)5ULL));
                    if (!t324) {
                        goto gm_lb48;
                    }
                    void * t325 = gm_l0;
                    gm_f_parse_effect_lit_cqei081((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t325);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb48:;
                {
                    uint8_t t326 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t327 = (uint8_t)(t326 == ((uint8_t)2ULL));
                    if (!t327) {
                        goto gm_lb49;
                    }
                    uint8_t t328 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                    uint8_t t329 = (uint8_t)(t328 == ((uint8_t)14ULL));
                    if (!t329) {
                        goto gm_lb49;
                    }
                    void * t330 = gm_l0;
                    gm_f_parse_import_s1hv231((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t330);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb49:;
            }
            {
                {
                    uint8_t t331 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t332 = (uint8_t)(t331 == ((uint8_t)2ULL));
                    if (!t332) {
                        goto gm_lb50;
                    }
                    uint8_t t333 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                    uint8_t t334 = (uint8_t)(t333 == ((uint8_t)13ULL));
                    if (!t334) {
                        goto gm_lb50;
                    }
                    void * t335 = gm_l0;
                    gm_b16_8 t336;
                    GM_ST(void *, (uint8_t *)&t336, (void *)(gm_sujvknhnh5am8));
                    GM_ST(uintptr_t, (uint8_t *)&t336 + 8, (uintptr_t)(18));
                    gm_t9qkh0rsooc8d t337 = gm_f_deny_in_head_06d9o22((void *)NULL, cx, NULL, t335, t336);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l23 = t337;
                    uint8_t t338 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
                    if (t338) {
                    } else {
                        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    void * t339 = gm_l0;
                    gm_f_parse_if_shktfou((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t339);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb50:;
                {
                    uint8_t t340 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t341 = (uint8_t)(t340 == ((uint8_t)2ULL));
                    if (!t341) {
                        goto gm_lb51;
                    }
                    uint8_t t342 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                    uint8_t t343 = (uint8_t)(t342 == ((uint8_t)17ULL));
                    if (!t343) {
                        goto gm_lb51;
                    }
                    void * t344 = gm_l0;
                    gm_b16_8 t345;
                    GM_ST(void *, (uint8_t *)&t345, (void *)(gm_sl7a8f8pe8le9));
                    GM_ST(uintptr_t, (uint8_t *)&t345 + 8, (uintptr_t)(20));
                    gm_t9qkh0rsooc8d t346 = gm_f_deny_in_head_06d9o22((void *)NULL, cx, NULL, t344, t345);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l24 = t346;
                    uint8_t t347 = (uint8_t)!((((uint8_t *)&gm_l24))[0] != 0);
                    if (t347) {
                    } else {
                        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    void * t348 = gm_l0;
                    gm_f_parse_match_1lcgsrh((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t348);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb51:;
                {
                    uint8_t t349 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t350 = (uint8_t)(t349 == ((uint8_t)2ULL));
                    if (!t350) {
                        goto gm_lb52;
                    }
                    uint8_t t351 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                    uint8_t t352 = (uint8_t)(t351 == ((uint8_t)31ULL));
                    if (!t352) {
                        goto gm_lb52;
                    }
                    void * t353 = gm_l0;
                    gm_b16_8 t354;
                    GM_ST(void *, (uint8_t *)&t354, (void *)(gm_s1llcn0p4qesk));
                    GM_ST(uintptr_t, (uint8_t *)&t354 + 8, (uintptr_t)(19));
                    gm_t9qkh0rsooc8d t355 = gm_f_deny_in_head_06d9o22((void *)NULL, cx, NULL, t353, t354);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l25 = t355;
                    uint8_t t356 = (uint8_t)!((((uint8_t *)&gm_l25))[0] != 0);
                    if (t356) {
                    } else {
                        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    {
                        void * t357 = gm_l0;
                        gm_t1s75i08qtptd t358;
                        memset(&t358, 0, sizeof t358);
                        gm_f_parse_with_hlmj8pt((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t357, &t358);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb52:;
                {
                    uint8_t t359 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t360 = (uint8_t)(t359 == ((uint8_t)2ULL));
                    if (!t360) {
                        goto gm_lb53;
                    }
                    uint8_t t361 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                    uint8_t t362 = (uint8_t)(t361 == ((uint8_t)12ULL));
                    if (!t362) {
                        goto gm_lb53;
                    }
                    void * t363 = gm_l0;
                    gm_b16_8 t364;
                    GM_ST(void *, (uint8_t *)&t364, (void *)(gm_sqm6u7rqmi1il));
                    GM_ST(uintptr_t, (uint8_t *)&t364 + 8, (uintptr_t)(18));
                    gm_t9qkh0rsooc8d t365 = gm_f_deny_in_head_06d9o22((void *)NULL, cx, NULL, t363, t364);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l26 = t365;
                    uint8_t t366 = (uint8_t)!((((uint8_t *)&gm_l26))[0] != 0);
                    if (t366) {
                    } else {
                        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    {
                        void * t367 = gm_l0;
                        gm_t1s75i08qtptd t368;
                        memset(&t368, 0, sizeof t368);
                        gm_f_parse_for_q8vk3da((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t367, &t368);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb53:;
            }
            {
                {
                    uint8_t t369 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t370 = (uint8_t)(t369 == ((uint8_t)2ULL));
                    if (!t370) {
                        goto gm_lb54;
                    }
                    uint8_t t371 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                    uint8_t t372 = (uint8_t)(t371 == ((uint8_t)23ULL));
                    if (!t372) {
                        goto gm_lb54;
                    }
                    void * t373 = gm_l0;
                    gm_f_parse_return_fjkmc1q((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t373);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb54:;
                {
                    uint8_t t374 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t375 = (uint8_t)(t374 == ((uint8_t)2ULL));
                    if (!t375) {
                        goto gm_lb55;
                    }
                    uint8_t t376 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                    uint8_t t377 = (uint8_t)(t376 == ((uint8_t)1ULL));
                    if (!t377) {
                        goto gm_lb55;
                    }
                    void * t378 = gm_l0;
                    gm_f_parse_break_hehputf((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t378);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb55:;
                {
                    uint8_t t379 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t380 = (uint8_t)(t379 == ((uint8_t)2ULL));
                    if (!t380) {
                        goto gm_lb56;
                    }
                    uint8_t t381 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                    uint8_t t382 = (uint8_t)(t381 == ((uint8_t)2ULL));
                    if (!t382) {
                        goto gm_lb56;
                    }
                    void * t383 = gm_l0;
                    gm_f_parse_continue_ertnf67((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t383);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb56:;
                {
                    uint8_t t384 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t385 = (uint8_t)(t384 == ((uint8_t)2ULL));
                    if (!t385) {
                        goto gm_lb57;
                    }
                    uint8_t t386 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                    uint8_t t387 = (uint8_t)(t386 == ((uint8_t)22ULL));
                    if (!t387) {
                        goto gm_lb57;
                    }
                    void * t388 = gm_l0;
                    gm_f_parse_resume_u919e4d((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t388);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb57:;
                {
                    uint8_t t389 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t390 = (uint8_t)(t389 == ((uint8_t)6ULL));
                    if (!t390) {
                        goto gm_lb58;
                    }
                    void * t391 = gm_l0;
                    gm_f_parse_intrinsic_4ou54h3((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t391);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb58:;
                {
                    uint8_t t392 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t393 = (uint8_t)(t392 == ((uint8_t)7ULL));
                    if (!t393) {
                        goto gm_lb59;
                    }
                    void * t394 = gm_l0;
                    gm_t9qkh0rsooc8d t395;
                    GM_ST(uint8_t, ((uint8_t *)&t395 + 0), ((uint8_t)0ULL));
                    gm_f_parse_attributed_00u9rjp((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t394, t395);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb59:;
                {
                    uint8_t t396 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t397 = (uint8_t)(t396 == ((uint8_t)2ULL));
                    if (!t397) {
                        goto gm_lb60;
                    }
                    uint8_t t398 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                    uint8_t t399 = (uint8_t)(t398 == ((uint8_t)18ULL));
                    if (!t399) {
                        goto gm_lb60;
                    }
                    void * t400 = gm_l0;
                    gm_tl874t2atnlh3 t401 = gm_l1;
                    gm_b16_8 t402;
                    GM_ST(void *, (uint8_t *)&t402, (void *)(gm_sb455a3lakuom));
                    GM_ST(uintptr_t, (uint8_t *)&t402 + 8, (uintptr_t)(59));
                    gm_b0_1 t403 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t400, t401, t402);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                    ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
gm_lb60:;
                {
                    uint8_t t404 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t405 = (uint8_t)(t404 == ((uint8_t)2ULL));
                    if (!t405) {
                        goto gm_lb61;
                    }
                    uint8_t t406 = GM_LD(uint8_t, ((((uint8_t *)&gm_l2) + 8) + 0));
                    uint8_t t407 = (uint8_t)(t406 == ((uint8_t)26ULL));
                    if (!t407) {
                        goto gm_lb61;
                    }
                    void * t408 = gm_l0;
                    gm_tl874t2atnlh3 t409 = gm_l1;
                    gm_b16_8 t410;
                    GM_ST(void *, (uint8_t *)&t410, (void *)(gm_slp04vsc9cddi));
                    GM_ST(uintptr_t, (uint8_t *)&t410 + 8, (uintptr_t)(48));
                    gm_b0_1 t411 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t408, t409, t410);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                    ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
gm_lb61:;
            }
            {
                {
                    void * t412 = gm_l0;
                    gm_b16_8 t413;
                    GM_ST(void *, (uint8_t *)&t413, (void *)(gm_s42atdm90l4do));
                    GM_ST(uintptr_t, (uint8_t *)&t413 + 8, (uintptr_t)(13));
                    gm_b0_1 t414 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t412, t413);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                    ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
gm_lb62:;
                gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 568, 5);
            }
        }
gm_lb11:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l16), 104);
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
inline __attribute__((aligned(4))) void gm_f_parse_range_o9o2al7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_range_o9o2al7 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 363u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l2;
    {
        void * t2 = gm_l0;
        gm_f_parse_prefix_671fi6d((void *)&gm_l2, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t3) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l1), (((uint8_t *)&gm_l2) + 8), 96);
    }
    {
        void * t4 = gm_l0;
        gm_t3fcbuehh3bs2 t5;
        gm_f_kind_k239kpg((void *)&t5, t4);
        uint8_t t6 = gm_f_binary_follows_jeb42bi(&t5);
        uint8_t t7 = (uint8_t)!t6;
        if (t7) {
            gm_t5si4verbkncp t8 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l1));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t8);
            goto gm_fdone;
        }
    }
    {
        void * t9 = gm_l0;
        gm_t5si4verbkncp t10 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l1));
        gm_f_range_from_5v6ko9m((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t9, &t10);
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
inline __attribute__((aligned(4))) void gm_f_parse_resume_u919e4d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_resume_u919e4d F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_toh0ootodhjue gm_l2; /* old */
    void * gm_l4; /* value */
    GM_STACK_CHECK(&F, 764u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t0u0j6voh3loe gm_l5;
    gm_t5asan7c3lidi gm_l6;
    gm_t5asan7c3lidi gm_l7;
    gm_t0u0j6voh3loe gm_l8;
    {
        void * t6 = gm_l0;
        uint32_t t7 = gm_f_lo_fp82gt4(t6);
        gm_l1 = t7;
        {
            void * t8 = gm_l0;
            gm_tm4pc0emhrv1g t9;
            gm_f_bump_q2i40re((void *)&t9, t8);
        }
        void * t10 = gm_l0;
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sp37n01cv12uv));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(30));
        gm_t9qkh0rsooc8d t12;
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)62ULL));
        gm_t0u0j6voh3loe t13 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t10, t12, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t13;
        uint8_t t14 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
        if (t14) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_tl874t2atnlh3 t15 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l5) + 4));
        void * t16 = gm_l0;
        gm_toh0ootodhjue t17;
        GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t17 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t17 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t18 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t16, GM_CONV(gm_cs3cuou245tr5f, t17)));
        gm_l2 = t18;
        {
            void * t19 = gm_l0;
            gm_f_parse_expr_bkb2n6e((void *)&gm_l6, (void *)NULL, cx, NULL, t19);
            if (gm_unw.kind) {
                goto gm_ld5_1;
            }
        }
        uint8_t t20 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
        if (t20) {
        } else {
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld5_1;
        }
        {
            memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l6) + 8), 96);
        }
        gm_l4 = ((void *)0);
        {
            {
                void * t21 = gm_l0;
                gm_t9qkh0rsooc8d t22;
                GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)57ULL));
                uint8_t t23 = gm_f_eat_qmock9g(t21, t22);
                if (!t23) {
                    goto gm_lb3;
                }
                void * t24 = gm_l0;
                gm_t9qkh0rsooc8d t25;
                GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)63ULL));
                uint8_t t26 = gm_f_at_54906rm(t24, t25);
                uint8_t t27 = (uint8_t)!t26;
                if (!t27) {
                    goto gm_lb3;
                }
                {
                    void * t28 = gm_l0;
                    gm_f_parse_expr_bkb2n6e((void *)&gm_l7, (void *)NULL, cx, NULL, t28);
                    if (gm_unw.kind) {
                        goto gm_ld5_1;
                    }
                }
                uint8_t t29 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                if (t29) {
                } else {
                    memset(&F.ret, 0, sizeof F.ret);
                    ((uint8_t *)&F.ret)[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                    goto gm_ld5_1;
                }
                {
                    void * t30 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l7) + 8)));
                    if (gm_unw.kind) {
                        goto gm_ld5_1;
                    }
                    gm_l4 = t30;
                }
                void * t31 = gm_l0;
                gm_t9qkh0rsooc8d t32;
                GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)57ULL));
                uint8_t t33 = gm_f_eat_qmock9g(t31, t32);
                goto gm_lb2;
            }
gm_lb3:;
        }
gm_lb2:;
        void * t34 = gm_l0;
        gm_b16_8 t35;
        GM_ST(void *, (uint8_t *)&t35, (void *)(gm_srde9g7jkr6t8));
        GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(18));
        gm_t9qkh0rsooc8d t36;
        GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)63ULL));
        gm_t0u0j6voh3loe t37 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t34, t36, t35);
        if (gm_unw.kind) {
            goto gm_ld5_1;
        }
        gm_l8 = t37;
        uint8_t t38 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
        if (t38) {
        } else {
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld5_1;
        }
        gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l8) + 4));
        {
            void * t40 = gm_l0;
            void * t41 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l3)));
            if (gm_unw.kind) {
                goto gm_ld5_1;
            }
            void * t42 = gm_l4;
            gm_t3mf58gv9kf3n t43;
            GM_ST(void *, ((uint8_t *)&t43 + 0), t41);
            GM_ST(void *, ((uint8_t *)&t43 + 8), t42);
            void * t44 = gm_l0;
            uint32_t t45 = gm_l1;
            gm_tgred596vnmpr t46;
            memset(&t46, 0, sizeof t46);
            GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)47ULL));
            GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t46 + 8), t43);
            gm_tl874t2atnlh3 t47 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t44, t45));
            gm_t5si4verbkncp t48;
            gm_f_mk_expr_53qj7nd((void *)&t48, t40, &t46, GM_CONV(gm_cseahvg8v7p0vs, t47));
            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
            ((uint8_t *)&F.ret)[0] = 0;
            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.ret + 8), t48);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld5_1;
        }
    }
    {
        void * t49 = gm_l0;
        gm_toh0ootodhjue t50 = gm_l2;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t49) + 128), t50);
    }
    goto gm_ls51;
gm_ld5_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t52 = gm_l0;
        gm_toh0ootodhjue t53 = gm_l2;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t52) + 128), t53);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls51:;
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
inline __attribute__((aligned(4))) void gm_f_parse_return_fjkmc1q(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_return_fjkmc1q F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    void * gm_l2; /* value */
    GM_STACK_CHECK(&F, 458u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l3;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l1 = t3;
    {
        void * t4 = gm_l0;
        gm_tm4pc0emhrv1g t5;
        gm_f_bump_q2i40re((void *)&t5, t4);
    }
    gm_l2 = ((void *)0);
    {
        void * t6 = gm_l0;
        gm_t3fcbuehh3bs2 t7;
        gm_f_kind_k239kpg((void *)&t7, t6);
        uint8_t t8 = gm_f_can_begin_expr_rmia9bs(&t7);
        if (t8) {
            {
                void * t9 = gm_l0;
                gm_f_parse_operand_o8cn39s((void *)&gm_l3, (void *)NULL, cx, NULL, t9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
            if (t10) {
            } else {
                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                void * t11 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l3) + 8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l2 = t11;
            }
        }
    }
    {
        void * t12 = gm_l0;
        void * t13 = gm_l2;
        void * t14 = gm_l0;
        uint32_t t15 = gm_l1;
        gm_tgred596vnmpr t16;
        memset(&t16, 0, sizeof t16);
        GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)44ULL));
        GM_ST(void *, ((uint8_t *)&t16 + 8), t13);
        gm_tl874t2atnlh3 t17 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t14, t15));
        gm_t5si4verbkncp t18;
        gm_f_mk_expr_53qj7nd((void *)&t18, t12, &t16, GM_CONV(gm_cseahvg8v7p0vs, t17));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t18);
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
inline __attribute__((aligned(4))) void gm_f_parse_shift_jium2c6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_shift_jium2c6 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 363u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l2;
    {
        void * t2 = gm_l0;
        gm_f_parse_prefix_671fi6d((void *)&gm_l2, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t3) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l1), (((uint8_t *)&gm_l2) + 8), 96);
    }
    {
        void * t4 = gm_l0;
        gm_t3fcbuehh3bs2 t5;
        gm_f_kind_k239kpg((void *)&t5, t4);
        uint8_t t6 = gm_f_binary_follows_jeb42bi(&t5);
        uint8_t t7 = (uint8_t)!t6;
        if (t7) {
            gm_t5si4verbkncp t8 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l1));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t8);
            goto gm_fdone;
        }
    }
    {
        void * t9 = gm_l0;
        gm_t5si4verbkncp t10 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l1));
        gm_f_shift_from_3cnaq25((void *)&(*(gm_t5asan7c3lidi *)gm_out), (void *)NULL, cx, NULL, t9, &t10);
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
inline __attribute__((aligned(4))) void gm_f_parse_subscript_1hujuhl(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_parse_subscript_1hujuhl F;
    void * gm_l0; /* p */
    uint32_t gm_l2; /* start */
    gm_tl874t2atnlh3 gm_l4; /* whole */
    gm_tao63pk3r18v5 gm_l6; /* x */
    gm_tao63pk3r18v5 gm_l7; /* sl */
    GM_STACK_CHECK(&F, 919u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_t121svsiagdbj gm_l8;
    gm_t0u0j6voh3loe gm_l9;
    gm_t5asan7c3lidi gm_l10;
    uint32_t t5 = GM_LD(uint32_t, ((((uint8_t *)&F.l1) + 80) + 4));
    gm_l2 = t5;
    {
        void * t6 = gm_l0;
        gm_tm4pc0emhrv1g t7;
        gm_f_bump_q2i40re((void *)&t7, t6);
    }
    {
        void * t8 = gm_l0;
        gm_f_parse_subscript_inner_dhgpovb((void *)&gm_l8, (void *)NULL, cx, NULL, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t9 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t9) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l8) + 8), 104);
    }
    void * t10 = gm_l0;
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sh0is7j09prt2));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(22));
    gm_t9qkh0rsooc8d t12;
    GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)65ULL));
    gm_t0u0j6voh3loe t13 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t10, t12, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t13;
    uint8_t t14 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t14) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t15 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l9) + 4));
    void * t16 = gm_l0;
    uint32_t t17 = gm_l2;
    gm_tl874t2atnlh3 t18 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t16, t17));
    gm_l4 = t18;
    {
        {
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)0ULL));
            if (!t20) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l5), (((uint8_t *)&F.l3) + 8), 96);
            }
            {
                void * t21 = gm_l0;
                void * t22 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l1)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t23 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l5)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t3mf58gv9kf3n t24;
                GM_ST(void *, ((uint8_t *)&t24 + 0), t22);
                GM_ST(void *, ((uint8_t *)&t24 + 8), t23);
                gm_tl874t2atnlh3 t25 = gm_l4;
                gm_tgred596vnmpr t26;
                memset(&t26, 0, sizeof t26);
                GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)19ULL));
                GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t26 + 8), t24);
                gm_t5si4verbkncp t27;
                gm_f_mk_expr_53qj7nd((void *)&t27, t21, &t26, GM_CONV(gm_cseahvg8v7p0vs, t25));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t27);
                goto gm_fdone;
            }
        }
gm_lb2:;
        {
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)1ULL));
            if (!t29) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&gm_l6), (((uint8_t *)&F.l3) + 8), 32);
            }
            {
                memmove(((uint8_t *)&gm_l7), ((uint8_t *)&gm_l6), 32);
            }
            {
                void * t30 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l1)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(void *, ((uint8_t *)&gm_l7), t30);
            }
            {
                void * t31 = gm_l0;
                gm_tao63pk3r18v5 t32 = GM_LD(gm_tao63pk3r18v5, ((uint8_t *)&gm_l7));
                gm_tl874t2atnlh3 t33 = gm_l4;
                gm_tgred596vnmpr t34;
                memset(&t34, 0, sizeof t34);
                GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)20ULL));
                GM_ST(gm_tao63pk3r18v5, ((uint8_t *)&t34 + 8), t32);
                gm_t5si4verbkncp t35;
                gm_f_mk_expr_53qj7nd((void *)&t35, t31, &t34, GM_CONV(gm_cseahvg8v7p0vs, t33));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t35);
                goto gm_fdone;
            }
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 455, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l10), 104);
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
__attribute__((aligned(4))) void gm_f_parse_subscript_inner_dhgpovb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_subscript_inner_dhgpovb F;
    void * gm_l0; /* p */
    gm_toh0ootodhjue gm_l1; /* old */
    void * gm_l2; /* placeholder */
    uint8_t gm_l3; /* inclusive */
    gm_tl874t2atnlh3 gm_l4; /* op_span */
    void * gm_l5; /* hi */
    gm_ts6oqppjh0ba3 gm_l7; /* op */
    void * gm_l8; /* lhs */
    void * gm_l9; /* rhs */
    uint8_t gm_l10; /* inclusive */
    uint8_t gm_l11; /* open */
    void * gm_l12; /* hi */
    GM_STACK_CHECK(&F, 1397u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l13;
    gm_tm4pc0emhrv1g gm_l14;
    gm_t5asan7c3lidi gm_l15;
    uint8_t gm_l16;
    gm_t5asan7c3lidi gm_l17;
    uint8_t gm_l18;
    {
        void * t13 = gm_l0;
        gm_toh0ootodhjue t14;
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t14 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t14 + 2), ((uint8_t)1));
        gm_toh0ootodhjue t15 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t13, GM_CONV(gm_cs3cuou245tr5f, t14)));
        gm_l1 = t15;
        {
            void * t16 = gm_l0;
            void * t17 = gm_l0;
            gm_tl874t2atnlh3 t18 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t17));
            gm_t5si4verbkncp t19;
            gm_f_error_expr_dhdi86k((void *)&t19, t16, GM_CONV(gm_cseahvg8v7p0vs, t18));
            void * t20 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &t19);
            if (gm_unw.kind) {
                goto gm_ld12_1;
            }
            gm_l2 = t20;
        }
        void * t21 = gm_l0;
        gm_t9qkh0rsooc8d t22;
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)50ULL));
        uint8_t t23 = gm_f_at_54906rm(t21, t22);
        if (t23) {
            gm_l13 = ((uint8_t)1);
        } else {
            void * t24 = gm_l0;
            gm_t9qkh0rsooc8d t25;
            GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)51ULL));
            uint8_t t26 = gm_f_at_54906rm(t24, t25);
            gm_l13 = t26;
        }
        uint8_t t27 = gm_l13;
        if (t27) {
            void * t28 = gm_l0;
            gm_t9qkh0rsooc8d t29;
            GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)51ULL));
            uint8_t t30 = gm_f_at_54906rm(t28, t29);
            gm_l3 = t30;
            {
                void * t31 = gm_l0;
                gm_f_bump_q2i40re((void *)&gm_l14, t31);
            }
            gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l14) + 32));
            gm_l4 = t32;
            gm_l5 = ((void *)0);
            void * t33 = gm_l0;
            gm_t9qkh0rsooc8d t34;
            GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)65ULL));
            uint8_t t35 = gm_f_at_54906rm(t33, t34);
            uint8_t t36 = (uint8_t)!t35;
            if (t36) {
                {
                    void * t37 = gm_l0;
                    gm_f_parse_expr_bkb2n6e((void *)&gm_l15, (void *)NULL, cx, NULL, t37);
                    if (gm_unw.kind) {
                        goto gm_ld12_1;
                    }
                }
                uint8_t t38 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                if (t38) {
                } else {
                    memset(&F.ret, 0, sizeof F.ret);
                    ((uint8_t *)&F.ret)[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                    goto gm_ld12_1;
                }
                {
                    void * t39 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l15) + 8)));
                    if (gm_unw.kind) {
                        goto gm_ld12_1;
                    }
                    gm_l5 = t39;
                }
            }
            {
                {
                    uint8_t t40 = gm_l3;
                    if (!t40) {
                        goto gm_lb3;
                    }
                    {
                        {
                            uint8_t t41 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
                            if (t41) {
                                goto gm_lb5;
                            }
                            gm_l16 = ((uint8_t)1);
                            goto gm_lb4;
                        }
gm_lb5:;
                        {
                            gm_l16 = ((uint8_t)0);
                            goto gm_lb4;
                        }
gm_lb6:;
                        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 480, 26);
                    }
gm_lb4:;
                    uint8_t t42 = gm_l16;
                    if (!t42) {
                        goto gm_lb3;
                    }
                    void * t43 = gm_l0;
                    gm_tl874t2atnlh3 t44 = gm_l4;
                    gm_b16_8 t45;
                    GM_ST(void *, (uint8_t *)&t45, (void *)(gm_skefd3dps40es));
                    GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(39));
                    gm_b0_1 t46 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t43, t44, t45);
                    if (gm_unw.kind) {
                        goto gm_ld12_1;
                    }
                    goto gm_lb2;
                }
gm_lb3:;
            }
gm_lb2:;
            {
                void * t47 = gm_l2;
                void * t48 = gm_l5;
                uint8_t t49 = gm_l3;
                gm_tao63pk3r18v5 t50;
                GM_ST(uint8_t, (uint8_t *)&t50 + 25, 0);
                GM_ST(uint16_t, (uint8_t *)&t50 + 26, 0);
                GM_ST(uint32_t, (uint8_t *)&t50 + 28, 0);
                GM_ST(void *, ((uint8_t *)&t50 + 0), t47);
                GM_ST(void *, ((uint8_t *)&t50 + 8), ((void *)0));
                GM_ST(void *, ((uint8_t *)&t50 + 16), t48);
                GM_ST(uint8_t, ((uint8_t *)&t50 + 24), t49);
                gm_tsfisufd8i8sc t51;
                memset(&t51, 0, sizeof t51);
                GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)1ULL));
                GM_ST(gm_tao63pk3r18v5, ((uint8_t *)&t51 + 8), t50);
                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                ((uint8_t *)&F.ret)[0] = 0;
                GM_ST(gm_tsfisufd8i8sc, ((uint8_t *)&F.ret + 8), t51);
                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                goto gm_ld12_1;
            }
        }
        {
            void * t52 = gm_l0;
            gm_f_parse_expr_bkb2n6e((void *)&gm_l17, (void *)NULL, cx, NULL, t52);
            if (gm_unw.kind) {
                goto gm_ld12_1;
            }
        }
        uint8_t t53 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
        if (t53) {
        } else {
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld12_1;
        }
        {
            memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l17) + 8), 96);
        }
        {
            {
                uint8_t t54 = GM_LD(uint8_t, ((((uint8_t *)&F.l6) + 8) + 0));
                uint8_t t55 = (uint8_t)(t54 == ((uint8_t)13ULL));
                if (!t55) {
                    goto gm_lb8;
                }
                gm_ts6oqppjh0ba3 t56 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)&F.l6) + 8) + 8));
                gm_l7 = t56;
                void * t57 = GM_LD(void *, (((((uint8_t *)&F.l6) + 8) + 8) + 8));
                gm_l8 = t57;
                void * t58 = GM_LD(void *, (((((uint8_t *)&F.l6) + 8) + 8) + 16));
                gm_l9 = t58;
                gm_ts6oqppjh0ba3 t59 = gm_l7;
                gm_ts6oqppjh0ba3 t60;
                GM_ST(uint8_t, (uint8_t *)&t60 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)10ULL));
                gm_ts6oqppjh0ba3 t61;
                GM_ST(uint8_t, (uint8_t *)&t61 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)11ULL));
                gm_t9ldr1q5hn9fq t62;
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t62 + 0), t60);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t62 + 2), t61);
                uint8_t t63 = 0;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t62) + 0, ((uint8_t *)&t59))) t63 = 1;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t62) + 2, ((uint8_t *)&t59))) t63 = 1;
                uint8_t t64 = (uint8_t)(t63);
                if (t64) {
                    gm_ts6oqppjh0ba3 t65 = gm_l7;
                    uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&t65) + 0));
                    uint8_t t67 = (uint8_t)((t66 == ((uint8_t)11ULL)));
                    gm_ts6oqppjh0ba3 t68;
                    GM_ST(uint8_t, (uint8_t *)&t68 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t68 + 0), ((uint8_t)11ULL));
                    gm_l10 = t67;
                    {
                        void * t69 = gm_l9;
                        uint8_t t70 = GM_LD(uint8_t, ((((uint8_t *)t69) + 8) + 0));
                        uint8_t t71 = (uint8_t)((t70 == ((uint8_t)49ULL)));
                        gm_tgred596vnmpr t72 = GM_LD(gm_tgred596vnmpr, (((uint8_t *)t69) + 8));
                        gm_tgred596vnmpr t73;
                        memset(&t73, 0, sizeof t73);
                        GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)49ULL));
                        if (t71) {
                            void * t74 = gm_l9;
                            gm_tl874t2atnlh3 t75 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t74) + 80));
                            uint8_t t76 = gm_f_is_empty_q2f0b93(GM_CONV(gm_cseahvg8v7p0vs, t75));
                            gm_l18 = t76;
                        } else {
                            gm_l18 = ((uint8_t)0);
                        }
                    }
                    uint8_t t77 = gm_l18;
                    gm_l11 = t77;
                    {
                        {
                            uint8_t t78 = gm_l11;
                            if (!t78) {
                                goto gm_lb10;
                            }
                            uint8_t t79 = gm_l10;
                            if (!t79) {
                                goto gm_lb10;
                            }
                            void * t80 = gm_l0;
                            gm_tl874t2atnlh3 t81 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l6) + 80));
                            gm_b16_8 t82;
                            GM_ST(void *, (uint8_t *)&t82, (void *)(gm_skefd3dps40es));
                            GM_ST(uintptr_t, (uint8_t *)&t82 + 8, (uintptr_t)(39));
                            gm_b0_1 t83 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t80, t81, t82);
                            if (gm_unw.kind) {
                                goto gm_ld12_1;
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                    }
gm_lb9:;
                    uint8_t t84 = gm_l11;
                    if (t84) {
                        gm_l12 = ((void *)0);
                    } else {
                        void * t85 = gm_l9;
                        gm_l12 = t85;
                    }
                    {
                        void * t86 = gm_l2;
                        void * t87 = gm_l8;
                        void * t88 = gm_l12;
                        uint8_t t89 = gm_l10;
                        gm_tao63pk3r18v5 t90;
                        GM_ST(uint8_t, (uint8_t *)&t90 + 25, 0);
                        GM_ST(uint16_t, (uint8_t *)&t90 + 26, 0);
                        GM_ST(uint32_t, (uint8_t *)&t90 + 28, 0);
                        GM_ST(void *, ((uint8_t *)&t90 + 0), t86);
                        GM_ST(void *, ((uint8_t *)&t90 + 8), t87);
                        GM_ST(void *, ((uint8_t *)&t90 + 16), t88);
                        GM_ST(uint8_t, ((uint8_t *)&t90 + 24), t89);
                        gm_tsfisufd8i8sc t91;
                        memset(&t91, 0, sizeof t91);
                        GM_ST(uint8_t, ((uint8_t *)&t91 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tao63pk3r18v5, ((uint8_t *)&t91 + 8), t90);
                        GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                        ((uint8_t *)&F.ret)[0] = 0;
                        GM_ST(gm_tsfisufd8i8sc, ((uint8_t *)&F.ret + 8), t91);
                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                        goto gm_ld12_1;
                    }
                }
                goto gm_lb7;
            }
gm_lb8:;
        }
gm_lb7:;
        {
            gm_t5si4verbkncp t92 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l6));
            gm_tsfisufd8i8sc t93;
            GM_ST(uint8_t, (uint8_t *)&t93 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t93 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t93 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)0ULL));
            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&t93 + 8), t92);
            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
            ((uint8_t *)&F.ret)[0] = 0;
            GM_ST(gm_tsfisufd8i8sc, ((uint8_t *)&F.ret + 8), t93);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld12_1;
        }
    }
    {
        void * t94 = gm_l0;
        gm_toh0ootodhjue t95 = gm_l1;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t94) + 128), t95);
    }
    goto gm_ls96;
gm_ld12_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t97 = gm_l0;
        gm_toh0ootodhjue t98 = gm_l1;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t97) + 128), t98);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls96:;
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
inline __attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_prefix_op_japctlh(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_prefix_op_japctlh F;
    gm_t3fcbuehh3bs2 gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 77u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_taari1s0m51a7 gm_l1;
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)8ULL));
            if (!t10) {
                goto gm_lb2;
            }
            uint8_t t11 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)1ULL));
            if (!t12) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t13;
            GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)0ULL));
            gm_taari1s0m51a7 t14;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t14), t13);
            ((uint8_t *)&t14)[1] = 1;
            gm_l1 = t14;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)8ULL));
            if (!t16) {
                goto gm_lb3;
            }
            uint8_t t17 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)9ULL));
            if (!t18) {
                goto gm_lb3;
            }
            gm_t9qkh0rsooc8d t19;
            GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)1ULL));
            gm_taari1s0m51a7 t20;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t20), t19);
            ((uint8_t *)&t20)[1] = 1;
            gm_l1 = t20;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)8ULL));
            if (!t22) {
                goto gm_lb4;
            }
            uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)7ULL));
            if (!t24) {
                goto gm_lb4;
            }
            gm_t9qkh0rsooc8d t25;
            GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)2ULL));
            gm_taari1s0m51a7 t26;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t26), t25);
            ((uint8_t *)&t26)[1] = 1;
            gm_l1 = t26;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)8ULL));
            if (!t28) {
                goto gm_lb5;
            }
            uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)46ULL));
            if (!t30) {
                goto gm_lb5;
            }
            gm_t9qkh0rsooc8d t31;
            GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)3ULL));
            gm_taari1s0m51a7 t32;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t32), t31);
            ((uint8_t *)&t32)[1] = 1;
            gm_l1 = t32;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)2ULL));
            if (!t34) {
                goto gm_lb6;
            }
            uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t36 = (uint8_t)(t35 == ((uint8_t)26ULL));
            if (!t36) {
                goto gm_lb6;
            }
            gm_t9qkh0rsooc8d t37;
            GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)4ULL));
            gm_taari1s0m51a7 t38;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t38), t37);
            ((uint8_t *)&t38)[1] = 1;
            gm_l1 = t38;
            goto gm_lb1;
        }
gm_lb6:;
        {
            gm_taari1s0m51a7 t39;
            memset(&t39, 0, sizeof t39);
            gm_l1 = t39;
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 325, 54);
    }
gm_lb1:;
    gm_taari1s0m51a7 t40 = gm_l1;
    F.ret = t40;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_prefix_op_japctlh_c(gm_t3fcbuehh3bs2 a0) { return gm_f_prefix_op_japctlh(&a0); }
inline __attribute__((aligned(4))) void gm_f_range_from_5v6ko9m(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_range_from_5v6ko9m F;
    void * gm_l0; /* p */
    gm_ts6oqppjh0ba3 gm_l3; /* op */
    uint8_t gm_l4; /* open */
    GM_STACK_CHECK(&F, 1127u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l7;
    uint8_t gm_l8;
    gm_t5asan7c3lidi gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    gm_t5asan7c3lidi gm_l12;
    {
        void * t5 = gm_l0;
        gm_t5si4verbkncp t6 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)a1));
        gm_f_bit_from_pu2bq19((void *)&gm_l7, (void *)NULL, cx, NULL, t5, &t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t7) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l7) + 8), 96);
    }
    gm_ts6oqppjh0ba3 t8;
    GM_ST(uint8_t, (uint8_t *)&t8 + 1, 0);
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)10ULL));
    gm_l3 = t8;
    void * t9 = gm_l0;
    gm_t9qkh0rsooc8d t10;
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)51ULL));
    uint8_t t11 = gm_f_at_54906rm(t9, t10);
    if (t11) {
        gm_ts6oqppjh0ba3 t12;
        GM_ST(uint8_t, (uint8_t *)&t12 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)11ULL));
        gm_l3 = t12;
    } else {
        void * t13 = gm_l0;
        gm_t9qkh0rsooc8d t14;
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)50ULL));
        uint8_t t15 = gm_f_at_54906rm(t13, t14);
        uint8_t t16 = (uint8_t)!t15;
        if (t16) {
            gm_t5si4verbkncp t17 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t17);
            goto gm_fdone;
        }
    }
    {
        void * t18 = gm_l0;
        gm_tm4pc0emhrv1g t19;
        gm_f_bump_q2i40re((void *)&t19, t18);
    }
    void * t20 = gm_l0;
    uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t20) + 128) + 2));
    if (t21) {
        void * t22 = gm_l0;
        gm_t9qkh0rsooc8d t23;
        GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)65ULL));
        uint8_t t24 = gm_f_at_54906rm(t22, t23);
        gm_l8 = t24;
    } else {
        gm_l8 = ((uint8_t)0);
    }
    uint8_t t25 = gm_l8;
    gm_l4 = t25;
    uint8_t t26 = gm_l4;
    if (t26) {
        void * t27 = gm_l0;
        void * t28 = gm_l0;
        gm_tl874t2atnlh3 t29 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t28));
        gm_tl874t2atnlh3 t30 = GM_CONV(gm_tl874t2atnlh3, gm_f_shrink_to_lo_iok07dh(GM_CONV(gm_cseahvg8v7p0vs, t29)));
        gm_f_error_expr_dhdi86k((void *)&F.l5, t27, GM_CONV(gm_cseahvg8v7p0vs, t30));
    } else {
        {
            void * t31 = gm_l0;
            gm_f_parse_bit_h83vs72((void *)&gm_l9, (void *)NULL, cx, NULL, t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t32 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
        if (t32) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l9) + 8), 96);
        }
    }
    {
        void * t33 = gm_l0;
        gm_ts6oqppjh0ba3 t34 = gm_l3;
        gm_t5si4verbkncp t35 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
        gm_t5si4verbkncp t36 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l5));
        gm_f_binary_41fr5r5((void *)&F.l6, (void *)NULL, cx, NULL, t33, t34, &t35, &t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t37 = gm_l0;
    gm_t9qkh0rsooc8d t38;
    GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)50ULL));
    uint8_t t39 = gm_f_at_54906rm(t37, t38);
    if (t39) {
        gm_l10 = ((uint8_t)1);
    } else {
        void * t40 = gm_l0;
        gm_t9qkh0rsooc8d t41;
        GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)51ULL));
        uint8_t t42 = gm_f_at_54906rm(t40, t41);
        gm_l10 = t42;
    }
    uint8_t t43 = gm_l10;
    if (t43) {
        void * t44 = gm_l0;
        void * t45 = gm_l0;
        gm_tl874t2atnlh3 t46 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t45));
        gm_b16_8 t47;
        GM_ST(void *, (uint8_t *)&t47, (void *)(gm_s1q0n6t6d7g6n));
        GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(33));
        gm_b0_1 t48 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t44, t46, t47);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            for (;;) {
                void * t49 = gm_l0;
                gm_t9qkh0rsooc8d t50;
                GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)50ULL));
                uint8_t t51 = gm_f_at_54906rm(t49, t50);
                if (t51) {
                    gm_l11 = ((uint8_t)1);
                } else {
                    void * t52 = gm_l0;
                    gm_t9qkh0rsooc8d t53;
                    GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)51ULL));
                    uint8_t t54 = gm_f_at_54906rm(t52, t53);
                    gm_l11 = t54;
                }
                uint8_t t55 = gm_l11;
                if (!t55) {
                    goto gm_lb1;
                }
                {
                    {
                        void * t56 = gm_l0;
                        gm_tm4pc0emhrv1g t57;
                        gm_f_bump_q2i40re((void *)&t57, t56);
                    }
                    {
                        void * t58 = gm_l0;
                        gm_f_parse_bit_h83vs72((void *)&gm_l12, (void *)NULL, cx, NULL, t58);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t59 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
                    if (t59) {
                    } else {
                        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    {
                    }
                }
gm_lb3:;
            }
        }
gm_lb1:;
    }
    {
        gm_t5si4verbkncp t60 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l6));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t60);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_ambiguous_try_9uehp8h(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2) {
    struct gm_fr_report_ambiguous_try_9uehp8h F;
    void * gm_l0; /* p */
    uint32_t gm_l2; /* end */
    gm_b16_8 gm_l4; /* w */
    GM_STACK_CHECK(&F, 753u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    uint8_t t2 = (uint8_t)((((uint8_t *)&F.l1))[40] != 0);
    if (t2) {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)&F.l1), 40);
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t3 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 24));
    gm_l4 = t3;
    {
        gm_tl874t2atnlh3 t4 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l3));
        gm_b16_8 t5 = gm_l4;
        gm_b16_8 t6 = gm_l4;
        gm_b16_8 t7 = gm_l4;
        gm_tfeab279c16rr t8;
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t5);
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 16), t6);
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 32), t7);
        gm_b16_8 t9 = gm_f_format_97n5glo((void *)NULL, cx, NULL, &t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_t4gut2c9fj1kt t11;
        gm_f_error_s6hn871((void *)&t11, (void *)NULL, cx, NULL, t4, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t11;
    }
    {
        void * t12 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t13 = gm_l4;
        gm_tnpifv20irnph t14;
        GM_ST(gm_b16_8, ((uint8_t *)&t14 + 0), t13);
        gm_b16_8 t15 = gm_f_format_rr0bp0v((void *)NULL, cx, NULL, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
        void * t17 = gm_l0;
        uint32_t t18 = GM_LD(uint32_t, ((uint8_t *)t17));
        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)&F.l3) + 16));
        uint32_t t20 = gm_l2;
        gm_t0vh9i8m50f41 t21;
        gm_f_parens_0pje0fd((void *)&t21, t18, t19, t20);
        F.l6 = t21;
        void * t22 = (void *)((uint8_t *)&F.l6);
        uint64_t t23 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t24;
        GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t22 + (uintptr_t)((uint64_t)0ULL) * 32)));
        GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
        gm_b0_1 t25 = gm_f_add_fix_edits_em0b48a((void *)NULL, cx, NULL, t12, t16, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t26 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t27 = gm_l4;
        gm_tnpifv20irnph t28;
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 0), t27);
        gm_b16_8 t29 = gm_f_format_77urtpo((void *)NULL, cx, NULL, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&t29));
        void * t31 = gm_l0;
        uint32_t t32 = GM_LD(uint32_t, ((uint8_t *)t31));
        uint32_t t33 = GM_LD(uint32_t, (((uint8_t *)&F.l3) + 4));
        uint32_t t34 = GM_LD(uint32_t, (((uint8_t *)&F.l3) + 12));
        gm_t0vh9i8m50f41 t35;
        gm_f_parens_0pje0fd((void *)&t35, t32, t33, t34);
        F.l7 = t35;
        void * t36 = (void *)((uint8_t *)&F.l7);
        uint64_t t37 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t38;
        GM_ST(void *, (uint8_t *)&t38, (void *)(((uint8_t *)t36 + (uintptr_t)((uint64_t)0ULL) * 32)));
        GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(t37));
        gm_b0_1 t39 = gm_f_add_fix_edits_em0b48a((void *)NULL, cx, NULL, t26, t30, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t40 = gm_l0;
        gm_b0_1 t41 = gm_f_report_diag_big1nsf((void *)NULL, cx, NULL, t40, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l5)));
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
inline __attribute__((aligned(4))) void gm_f_shift_from_3cnaq25(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_shift_from_3cnaq25 F;
    void * gm_l0; /* p */
    gm_ts6oqppjh0ba3 gm_l3; /* op */
    GM_STACK_CHECK(&F, 1232u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l6;
    gm_tt7vn9ehj0acr gm_l7;
    gm_t5asan7c3lidi gm_l8;
    uint8_t gm_l9;
    gm_tt7vn9ehj0acr gm_l10;
    uint8_t gm_l11;
    gm_tt7vn9ehj0acr gm_l12;
    gm_t5asan7c3lidi gm_l13;
    {
        void * t11 = gm_l0;
        gm_t5si4verbkncp t12 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)a1));
        gm_f_add_from_7os0rvi((void *)&gm_l6, (void *)NULL, cx, NULL, t11, &t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t13) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l6) + 8), 96);
    }
    {
        void * t14 = gm_l0;
        gm_t3fcbuehh3bs2 t15;
        gm_f_kind_k239kpg((void *)&t15, t14);
        gm_tt7vn9ehj0acr t16 = gm_f_shift_op_sro3o9l(&t15);
        gm_l7 = t16;
    }
    uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l7))[2] != 0);
    if (t17) {
        gm_ts6oqppjh0ba3 t18 = GM_LD(gm_ts6oqppjh0ba3, ((uint8_t *)&gm_l7));
        gm_l3 = t18;
    } else {
        gm_t5si4verbkncp t19 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t19);
        goto gm_fdone;
    }
    {
        void * t20 = gm_l0;
        gm_tm4pc0emhrv1g t21;
        gm_f_bump_q2i40re((void *)&t21, t20);
    }
    {
        void * t22 = gm_l0;
        gm_f_parse_add_dh9nvbt((void *)&gm_l8, (void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t23 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t23) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l8) + 8), 96);
    }
    void * t24 = (void *)((uint8_t *)&F.l2);
    uint8_t t25 = gm_f_is_arith_l6b4tpf(t24);
    if (t25) {
        void * t26 = gm_l0;
        gm_tl874t2atnlh3 t27 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l2) + 80));
        gm_b16_8 t28;
        GM_ST(void *, (uint8_t *)&t28, (void *)(gm_s4puodol85qqo));
        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(54));
        gm_b0_1 t29 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t26, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t30 = (void *)((uint8_t *)&F.l4);
        uint8_t t31 = gm_f_is_arith_l6b4tpf(t30);
        if (t31) {
            void * t32 = gm_l0;
            gm_tl874t2atnlh3 t33 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l4) + 80));
            gm_b16_8 t34;
            GM_ST(void *, (uint8_t *)&t34, (void *)(gm_s4puodol85qqo));
            GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(54));
            gm_b0_1 t35 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t32, t33, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    {
        void * t36 = gm_l0;
        gm_ts6oqppjh0ba3 t37 = gm_l3;
        gm_t5si4verbkncp t38 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
        gm_t5si4verbkncp t39 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l4));
        gm_f_binary_41fr5r5((void *)&F.l5, (void *)NULL, cx, NULL, t36, t37, &t38, &t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t40 = gm_l0;
        gm_t3fcbuehh3bs2 t41;
        gm_f_kind_k239kpg((void *)&t41, t40);
        gm_tt7vn9ehj0acr t42 = gm_f_shift_op_sro3o9l(&t41);
        gm_l10 = t42;
    }
    {
        {
            uint8_t t43 = (uint8_t)((((uint8_t *)&gm_l10))[2] != 0);
            if (t43) {
                goto gm_lb2;
            }
            gm_l9 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l9 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 280, 8);
    }
gm_lb1:;
    uint8_t t44 = gm_l9;
    if (t44) {
        void * t45 = gm_l0;
        void * t46 = gm_l0;
        gm_tl874t2atnlh3 t47 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t46));
        gm_b16_8 t48;
        GM_ST(void *, (uint8_t *)&t48, (void *)(gm_ssf8mqtfpipac));
        GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(44));
        gm_b0_1 t49 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t45, t47, t48);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            for (;;) {
                void * t50 = gm_l0;
                gm_t3fcbuehh3bs2 t51;
                gm_f_kind_k239kpg((void *)&t51, t50);
                gm_tt7vn9ehj0acr t52 = gm_f_shift_op_sro3o9l(&t51);
                gm_l12 = t52;
                {
                    {
                        uint8_t t53 = (uint8_t)((((uint8_t *)&gm_l12))[2] != 0);
                        if (t53) {
                            goto gm_lb8;
                        }
                        gm_l11 = ((uint8_t)0);
                        goto gm_lb7;
                    }
gm_lb8:;
                    {
                        gm_l11 = ((uint8_t)1);
                        goto gm_lb7;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 282, 15);
                }
gm_lb7:;
                uint8_t t54 = gm_l11;
                if (!t54) {
                    goto gm_lb4;
                }
                {
                    {
                        void * t55 = gm_l0;
                        gm_tm4pc0emhrv1g t56;
                        gm_f_bump_q2i40re((void *)&t56, t55);
                    }
                    {
                        void * t57 = gm_l0;
                        gm_f_parse_add_dh9nvbt((void *)&gm_l13, (void *)NULL, cx, NULL, t57);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t58 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
                    if (t58) {
                    } else {
                        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    {
                    }
                }
gm_lb6:;
            }
        }
gm_lb4:;
    }
    {
        gm_t5si4verbkncp t59 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l5));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t59);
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
inline __attribute__((aligned(4))) gm_tt7vn9ehj0acr gm_f_shift_op_sro3o9l(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_shift_op_sro3o9l F;
    gm_t3fcbuehh3bs2 gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tt7vn9ehj0acr gm_l1;
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)8ULL));
            if (!t10) {
                goto gm_lb2;
            }
            uint8_t t11 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)5ULL));
            if (!t12) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t13;
            GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)0ULL));
            gm_ts6oqppjh0ba3 t14;
            GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)3ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t14 + 1), t13);
            gm_tt7vn9ehj0acr t15;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t15), t14);
            ((uint8_t *)&t15)[2] = 1;
            gm_l1 = t15;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)8ULL));
            if (!t17) {
                goto gm_lb3;
            }
            uint8_t t18 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)13ULL));
            if (!t19) {
                goto gm_lb3;
            }
            gm_t9qkh0rsooc8d t20;
            GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)1ULL));
            gm_ts6oqppjh0ba3 t21;
            GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)3ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t21 + 1), t20);
            gm_tt7vn9ehj0acr t22;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t22), t21);
            ((uint8_t *)&t22)[2] = 1;
            gm_l1 = t22;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)8ULL));
            if (!t24) {
                goto gm_lb4;
            }
            uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)17ULL));
            if (!t26) {
                goto gm_lb4;
            }
            gm_t9qkh0rsooc8d t27;
            GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)2ULL));
            gm_ts6oqppjh0ba3 t28;
            GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)3ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t28 + 1), t27);
            gm_tt7vn9ehj0acr t29;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t29), t28);
            ((uint8_t *)&t29)[2] = 1;
            gm_l1 = t29;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)8ULL));
            if (!t31) {
                goto gm_lb5;
            }
            uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)21ULL));
            if (!t33) {
                goto gm_lb5;
            }
            gm_t9qkh0rsooc8d t34;
            GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)3ULL));
            gm_ts6oqppjh0ba3 t35;
            GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)3ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t35 + 1), t34);
            gm_tt7vn9ehj0acr t36;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t36), t35);
            ((uint8_t *)&t36)[2] = 1;
            gm_l1 = t36;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t38 = (uint8_t)(t37 == ((uint8_t)8ULL));
            if (!t38) {
                goto gm_lb6;
            }
            uint8_t t39 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)6ULL));
            if (!t40) {
                goto gm_lb6;
            }
            gm_ts6oqppjh0ba3 t41;
            GM_ST(uint8_t, (uint8_t *)&t41 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)6ULL));
            gm_tt7vn9ehj0acr t42;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t42), t41);
            ((uint8_t *)&t42)[2] = 1;
            gm_l1 = t42;
            goto gm_lb1;
        }
gm_lb6:;
        {
            gm_tt7vn9ehj0acr t43;
            memset(&t43, 0, sizeof t43);
            gm_l1 = t43;
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 52, 54);
    }
gm_lb1:;
    gm_tt7vn9ehj0acr t44 = gm_l1;
    F.ret = t44;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tt7vn9ehj0acr gm_f_shift_op_sro3o9l_c(gm_t3fcbuehh3bs2 a0) { return gm_f_shift_op_sro3o9l(&a0); }
inline __attribute__((aligned(4))) void gm_f_while_expr_9jutp78(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_while_expr_9jutp78 F;
    void * gm_l0; /* p */
    gm_t08olq97rscn3 gm_l2; /* l */
    uint32_t gm_l3; /* start */
    gm_tl874t2atnlh3 gm_l5; /* whole */
    GM_STACK_CHECK(&F, 878u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_t6p5e2p1773co gm_l7;
    {
        {
            uint8_t t4 = (uint8_t)((((uint8_t *)&F.l1))[32] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 32);
            uint32_t t5 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 16) + 4));
            gm_l3 = t5;
            goto gm_lb1;
        }
gm_lb2:;
        void * t6 = gm_l0;
        uint32_t t7 = gm_f_lo_fp82gt4(t6);
        gm_l3 = t7;
    }
gm_lb1:;
    {
        void * t8 = gm_l0;
        gm_t1s75i08qtptd t9 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_f_parse_while_gvp1mcm((void *)&gm_l7, (void *)NULL, cx, NULL, t8, &t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t10) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l7) + 8), 120);
    }
    void * t11 = gm_l0;
    uint32_t t12 = gm_l3;
    gm_tl874t2atnlh3 t13 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t11, t12));
    gm_l5 = t13;
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_ir0h3tc((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t14;
    }
    {
        void * t15 = (void *)((uint8_t *)&F.l6);
        void * t16 = gm_l0;
        uint32_t t17 = gm_f_next_id_a7upaf4(t16);
        gm_tl874t2atnlh3 t18 = gm_l5;
        gm_t47bjljfsjgq0 t19 = GM_LD(gm_t47bjljfsjgq0, ((uint8_t *)&F.l4));
        gm_tvci7avqdv94q t20;
        GM_ST(uint32_t, (uint8_t *)&t20 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t20 + 140, 0);
        GM_ST(uint32_t, ((uint8_t *)&t20 + 0), t17);
        GM_ST(gm_t47bjljfsjgq0, ((uint8_t *)&t20 + 8), t19);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t20 + 128), t18);
        gm_b0_1 t21 = gm_f_push_d6c76ud((void *)NULL, cx, NULL, t15, &t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t22 = gm_l0;
        void * t23 = gm_l0;
        uint32_t t24 = gm_f_next_id_a7upaf4(t23);
        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_tl874t2atnlh3 t26 = gm_l5;
        gm_t79rbdv4rafe5 t27;
        GM_ST(uint32_t, (uint8_t *)&t27 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t27 + 36, 0);
        GM_ST(uint32_t, ((uint8_t *)&t27 + 0), t24);
        GM_ST(gm_b16_8, ((uint8_t *)&t27 + 8), t25);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t27 + 24), t26);
        gm_tl874t2atnlh3 t28 = gm_l5;
        gm_tgred596vnmpr t29;
        GM_ST(uint8_t, (uint8_t *)&t29 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t29 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t29 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t29 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t29 + 56, 0);
        GM_ST(uint64_t, (uint8_t *)&t29 + 64, 0);
        GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)43ULL));
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t29 + 8), t27);
        gm_t5si4verbkncp t30;
        gm_f_mk_expr_53qj7nd((void *)&t30, t22, &t29, GM_CONV(gm_cseahvg8v7p0vs, t28));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t30);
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
inline __attribute__((aligned(4))) void * gm_f_with_type_params_dmc83ba(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_with_type_params_dmc83ba F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l1; /* params */
    gm_b16_8 gm_l2; /* where_ */
    void * gm_l3; /* st */
    void * gm_l4; /* lit */
    void * gm_l5; /* u */
    void * gm_l6; /* lit */
    GM_STACK_CHECK(&F, 800u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    void * t12 = gm_l0;
    {
        {
            uint8_t t13 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)31ULL));
            if (!t14) {
                goto gm_lb2;
            }
            void * t15 = GM_LD(void *, ((((uint8_t *)t12) + 8) + 8));
            gm_l3 = t15;
            void * t16 = gm_l3;
            {
                {
                    uint8_t t17 = (uint8_t)((((uint8_t *)t16))[16] != 0);
                    if (t17) {
                        goto gm_lb4;
                    }
                    gm_l9 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l9 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 940, 16);
            }
gm_lb3:;
            uint8_t t18 = gm_l9;
            if (t18) {
                gm_l8 = ((uint8_t)1);
            } else {
                void * t19 = gm_l3;
                uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)t19) + 24) + 8));
                uint8_t t21 = (t20 > ((uint64_t)0ULL));
                gm_l8 = t21;
            }
            uint8_t t22 = gm_l8;
            if (t22) {
                F.ret = ((void *)0);
                goto gm_fret;
            }
            {
                void * t23 = gm_l3;
                void * t24 = gm_f_new_hq21sop((void *)NULL, cx, NULL, &(*(gm_tj7j8jssama8n *)((uint8_t *)t23)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kg2jo8oslf8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l4 = t24;
            }
            {
                void * t25 = gm_l4;
                gm_b16_8 t26 = gm_l1;
                gm_th2lqbo77pvsc t27;
                GM_ST(uint8_t, (uint8_t *)&t27 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&t27 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&t27 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t27), t26);
                ((uint8_t *)&t27)[16] = 1;
                GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)t25), t27);
            }
            void * t28 = gm_l4;
            gm_b16_8 t29 = gm_l2;
            GM_ST(gm_b16_8, (((uint8_t *)t28) + 24), t29);
            {
                void * t30 = gm_l0;
                uint32_t t31 = GM_LD(uint32_t, ((uint8_t *)t30));
                void * t32 = gm_l4;
                void * t33 = gm_l0;
                gm_tl874t2atnlh3 t34 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t33) + 80));
                gm_tgred596vnmpr t35;
                memset(&t35, 0, sizeof t35);
                GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)31ULL));
                GM_ST(void *, ((uint8_t *)&t35 + 8), t32);
                gm_t5si4verbkncp t36;
                GM_ST(uint32_t, (uint8_t *)&t36 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t36 + 92, 0);
                GM_ST(uint32_t, ((uint8_t *)&t36 + 0), t31);
                GM_ST(gm_tgred596vnmpr, ((uint8_t *)&t36 + 8), t35);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t36 + 80), t34);
                void * t37 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t37;
                goto gm_fret;
            }
        }
gm_lb2:;
        {
            uint8_t t38 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)32ULL));
            if (!t39) {
                goto gm_lb6;
            }
            void * t40 = GM_LD(void *, ((((uint8_t *)t12) + 8) + 8));
            gm_l5 = t40;
            void * t41 = gm_l5;
            {
                {
                    uint8_t t42 = (uint8_t)(((((uint8_t *)t41) + 8))[16] != 0);
                    if (t42) {
                        goto gm_lb8;
                    }
                    gm_l11 = ((uint8_t)0);
                    goto gm_lb7;
                }
gm_lb8:;
                {
                    gm_l11 = ((uint8_t)1);
                    goto gm_lb7;
                }
gm_lb9:;
                gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 947, 16);
            }
gm_lb7:;
            uint8_t t43 = gm_l11;
            if (t43) {
                gm_l10 = ((uint8_t)1);
            } else {
                void * t44 = gm_l5;
                uint64_t t45 = GM_LD(uint64_t, ((((uint8_t *)t44) + 32) + 8));
                uint8_t t46 = (t45 > ((uint64_t)0ULL));
                gm_l10 = t46;
            }
            uint8_t t47 = gm_l10;
            if (t47) {
                F.ret = ((void *)0);
                goto gm_fret;
            }
            {
                void * t48 = gm_l5;
                void * t49 = gm_f_new_jpqes5m((void *)NULL, cx, NULL, &(*(gm_tg8732ngbnf0p *)((uint8_t *)t48)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k3dk9trh827)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t49;
            }
            {
                void * t50 = gm_l6;
                gm_b16_8 t51 = gm_l1;
                gm_th2lqbo77pvsc t52;
                GM_ST(uint8_t, (uint8_t *)&t52 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&t52 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&t52 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t52), t51);
                ((uint8_t *)&t52)[16] = 1;
                GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t50) + 8), t52);
            }
            void * t53 = gm_l6;
            gm_b16_8 t54 = gm_l2;
            GM_ST(gm_b16_8, (((uint8_t *)t53) + 32), t54);
            {
                void * t55 = gm_l0;
                uint32_t t56 = GM_LD(uint32_t, ((uint8_t *)t55));
                void * t57 = gm_l6;
                void * t58 = gm_l0;
                gm_tl874t2atnlh3 t59 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t58) + 80));
                gm_tgred596vnmpr t60;
                memset(&t60, 0, sizeof t60);
                GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)32ULL));
                GM_ST(void *, ((uint8_t *)&t60 + 8), t57);
                gm_t5si4verbkncp t61;
                GM_ST(uint32_t, (uint8_t *)&t61 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t61 + 92, 0);
                GM_ST(uint32_t, ((uint8_t *)&t61 + 0), t56);
                GM_ST(gm_tgred596vnmpr, ((uint8_t *)&t61 + 8), t60);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t61 + 80), t59);
                void * t62 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &t61);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t62;
                goto gm_fret;
            }
        }
gm_lb6:;
        {
            F.ret = ((void *)0);
            goto gm_fret;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_src0dtioet3p4f6, 938, 5);
    }
gm_lb1:;
    void * t63 = gm_l7;
    F.ret = t63;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
