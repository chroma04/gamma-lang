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
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; uint64_t f3; } gm_t66j1im9ip128;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; void * f2; } gm_ta612fil812pm;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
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
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; gm_b16_8 f2; gm_t88rcucg1b7uk f3; uint8_t p4[4]; void * f4; } gm_t4tm0650nn5to;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_t5v0c8ia6a5mo;
_Static_assert(sizeof(gm_t66j1im9ip128) == 32 && _Alignof(gm_t66j1im9ip128) == 8 && offsetof(gm_t66j1im9ip128, f0) == 0 && offsetof(gm_t66j1im9ip128, f1) == 8 && offsetof(gm_t66j1im9ip128, f2) == 16 && offsetof(gm_t66j1im9ip128, f3) == 24, "layout of `ScopeMark`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; } f1; } gm_t8588ma2cr9d7;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { gm_tmn7n0n9raou5 f0; void * f1; } gm_t8jsc4n9vp2ib;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta612fil812pm) == 24 && _Alignof(gm_ta612fil812pm) == 8 && offsetof(gm_ta612fil812pm, f0) == 0 && offsetof(gm_ta612fil812pm, f1) == 8 && offsetof(gm_ta612fil812pm, f2) == 16, "layout of `(is_and: bool, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_b16_8 f2; gm_b16_8 f3; } gm_tammvh1iespi3;
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { void * f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tcpfb8f2ne9p9;
typedef struct { gm_t66j1im9ip128 f0; uint8_t f1; uint8_t pe[7]; } gm_td8hfgklo8dil;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; } gm_tekl8c9g34a9k;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tep2drsl9408b;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; void * f3; } gm_thauogv4l0dc9;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tk9n3vlila9qg;
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; uint64_t f3; gm_b16_8 f4; uint64_t f5; uint64_t f6; uint64_t f7; } gm_tkhl5gcodu1a6;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_b16_8 f2; void * f3; } gm_tl93vjpcesj48;
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { uint32_t f0; uint32_t f1; gm_t88rcucg1b7uk f2; gm_tl874t2atnlh3 f3; void * f4; } gm_totpdkk0mbgg9;
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; uint64_t f1; } gm_trevnmecc5pjt;
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_ts78ca2amthgu;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
typedef struct { gm_tiilmfd16v3fc f0; gm_b16_8 f1; } gm_t1cs2fjnrqap1;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; gm_tkn42u7na3t81 v1; } f1; } gm_t1qr0p6kln6tf;
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; gm_tpe1hv3fekn05 v1; } f1; } gm_t4lnf71mruqpt;
_Static_assert(sizeof(gm_t4tm0650nn5to) == 56 && _Alignof(gm_t4tm0650nn5to) == 8 && offsetof(gm_t4tm0650nn5to, f0) == 0 && offsetof(gm_t4tm0650nn5to, f1) == 16 && offsetof(gm_t4tm0650nn5to, f2) == 24 && offsetof(gm_t4tm0650nn5to, f3) == 40 && offsetof(gm_t4tm0650nn5to, f4) == 48, "layout of `OpInfo`");
_Static_assert(sizeof(gm_t5v0c8ia6a5mo) == 56 && _Alignof(gm_t5v0c8ia6a5mo) == 8 && offsetof(gm_t5v0c8ia6a5mo, f0) == 0 && offsetof(gm_t5v0c8ia6a5mo, f1) == 16 && offsetof(gm_t5v0c8ia6a5mo, f2) == 20 && offsetof(gm_t5v0c8ia6a5mo, f3) == 32 && offsetof(gm_t5v0c8ia6a5mo, f4) == 40 && offsetof(gm_t5v0c8ia6a5mo, f5) == 48, "layout of `ParamInfo`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_t8588ma2cr9d7) == 12 && _Alignof(gm_t8588ma2cr9d7) == 4 && offsetof(gm_t8588ma2cr9d7, f0) == 0 && offsetof(gm_t8588ma2cr9d7, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { gm_t08olq97rscn3 f0; gm_b16_8 f1; void * f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_t99vmhfllumbh;
typedef struct { uint64_t f0; gm_tkhl5gcodu1a6 f1; } gm_t9gtoko04lpgj;
typedef struct { gm_t8588ma2cr9d7 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_t9q8lhljes74c;
_Static_assert(sizeof(gm_tammvh1iespi3) == 56 && _Alignof(gm_tammvh1iespi3) == 8 && offsetof(gm_tammvh1iespi3, f0) == 0 && offsetof(gm_tammvh1iespi3, f1) == 16 && offsetof(gm_tammvh1iespi3, f2) == 24 && offsetof(gm_tammvh1iespi3, f3) == 40, "layout of `EffectInfo`");
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
_Static_assert(sizeof(gm_tcpfb8f2ne9p9) == 16 && _Alignof(gm_tcpfb8f2ne9p9) == 8 && offsetof(gm_tcpfb8f2ne9p9, f0) == 0 && offsetof(gm_tcpfb8f2ne9p9, f1) == 8, "layout of `(cont: ^Expr, r: Ty)`");
_Static_assert(sizeof(gm_td8hfgklo8dil) == 40 && _Alignof(gm_td8hfgklo8dil) == 8 && offsetof(gm_td8hfgklo8dil, f0) == 0 && offsetof(gm_td8hfgklo8dil, f1) == 32, "layout of `?ScopeMark`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
_Static_assert(sizeof(gm_tekl8c9g34a9k) == 32 && _Alignof(gm_tekl8c9g34a9k) == 8 && offsetof(gm_tekl8c9g34a9k, f0) == 0 && offsetof(gm_tekl8c9g34a9k, f1) == 16 && offsetof(gm_tekl8c9g34a9k, f2) == 20, "layout of `DeclWithCheck`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tep2drsl9408b) == 24 && _Alignof(gm_tep2drsl9408b) == 8 && offsetof(gm_tep2drsl9408b, f0) == 0 && offsetof(gm_tep2drsl9408b, f1) == 16, "layout of `(addr: string, t: Ty)`");
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
typedef struct { gm_tnpifv20irnph f0; uint8_t f1; uint8_t pe[7]; } gm_teseu4tn5o422;
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
typedef struct { uint64_t f0; gm_t5v0c8ia6a5mo f1; } gm_tgsvmddj3e85e;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thauogv4l0dc9) == 32 && _Alignof(gm_thauogv4l0dc9) == 8 && offsetof(gm_thauogv4l0dc9, f0) == 0 && offsetof(gm_thauogv4l0dc9, f1) == 4 && offsetof(gm_thauogv4l0dc9, f2) == 8 && offsetof(gm_thauogv4l0dc9, f3) == 24, "layout of `HandlerBreak`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
typedef struct { gm_trqfvmjtt4sij f0; gm_trqfvmjtt4sij f1; gm_trqfvmjtt4sij f2; gm_trqfvmjtt4sij f3; uint8_t f4; uint8_t pe[7]; } gm_tieqmg4s05m8e;
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
typedef struct { gm_tiilmfd16v3fc f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tj44oivvogvtl;
typedef struct { gm_t5v0c8ia6a5mo f0; uint8_t f1; uint8_t pe[7]; } gm_tj8m6gmlgjilo;
_Static_assert(sizeof(gm_tk9n3vlila9qg) == 40 && _Alignof(gm_tk9n3vlila9qg) == 8 && offsetof(gm_tk9n3vlila9qg, f0) == 0 && offsetof(gm_tk9n3vlila9qg, f1) == 16 && offsetof(gm_tk9n3vlila9qg, f2) == 32, "layout of `(lib: string, link_name: string, variadic: bool)`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkhl5gcodu1a6) == 80 && _Alignof(gm_tkhl5gcodu1a6) == 8 && offsetof(gm_tkhl5gcodu1a6, f0) == 0 && offsetof(gm_tkhl5gcodu1a6, f1) == 8 && offsetof(gm_tkhl5gcodu1a6, f2) == 16 && offsetof(gm_tkhl5gcodu1a6, f3) == 32 && offsetof(gm_tkhl5gcodu1a6, f4) == 40 && offsetof(gm_tkhl5gcodu1a6, f5) == 56 && offsetof(gm_tkhl5gcodu1a6, f6) == 64 && offsetof(gm_tkhl5gcodu1a6, f7) == 72, "layout of `PendingHandler`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tl93vjpcesj48) == 48 && _Alignof(gm_tl93vjpcesj48) == 8 && offsetof(gm_tl93vjpcesj48, f0) == 0 && offsetof(gm_tl93vjpcesj48, f1) == 8 && offsetof(gm_tl93vjpcesj48, f2) == 24 && offsetof(gm_tl93vjpcesj48, f3) == 40, "layout of `NestedFn`");
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; gm_b16_8 f3; uint8_t f4; uint8_t pe[7]; } gm_tme3qhp89m2de;
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_totpdkk0mbgg9) == 32 && _Alignof(gm_totpdkk0mbgg9) == 8 && offsetof(gm_totpdkk0mbgg9, f0) == 0 && offsetof(gm_totpdkk0mbgg9, f1) == 4 && offsetof(gm_totpdkk0mbgg9, f2) == 8 && offsetof(gm_totpdkk0mbgg9, f3) == 12 && offsetof(gm_totpdkk0mbgg9, f4) == 24, "layout of `LabelBreak`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { gm_trqfvmjtt4sij f0; uint8_t f1; uint8_t pe[7]; } gm_tqetrgo0q24b5;
typedef struct { gm_tiilmfd16v3fc f0; uint8_t f1; uint8_t pe[7]; } gm_tqu3m2l3n8mnc;
_Static_assert(sizeof(gm_trevnmecc5pjt) == 24 && _Alignof(gm_trevnmecc5pjt) == 8 && offsetof(gm_trevnmecc5pjt, f0) == 0 && offsetof(gm_trevnmecc5pjt, f1) == 16, "layout of `Shielded`");
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_ts78ca2amthgu) == 40 && _Alignof(gm_ts78ca2amthgu) == 8 && offsetof(gm_ts78ca2amthgu, f0) == 0 && offsetof(gm_ts78ca2amthgu, f1) == 8 && offsetof(gm_ts78ca2amthgu, f2) == 24, "layout of `(ty: Ty, name: string, span: Span)`");
typedef struct { gm_th2lqbo77pvsc f0; uint32_t f1; uint8_t pe[4]; } gm_tuanp0jbrlb6j;
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
typedef struct { gm_tcpfb8f2ne9p9 f0; uint8_t f1; uint8_t pe[7]; } gm_tuqc9k0g5qf5e;
_Static_assert(sizeof(gm_t1cs2fjnrqap1) == 40 && _Alignof(gm_t1cs2fjnrqap1) == 8 && offsetof(gm_t1cs2fjnrqap1, f0) == 0 && offsetof(gm_t1cs2fjnrqap1, f1) == 24, "layout of `HandlerLit`");
_Static_assert(sizeof(gm_t1qr0p6kln6tf) == 12 && _Alignof(gm_t1qr0p6kln6tf) == 4 && offsetof(gm_t1qr0p6kln6tf, f0) == 0 && offsetof(gm_t1qr0p6kln6tf, f1) == 4, "layout of `LabelValue`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_t4lnf71mruqpt) == 32 && _Alignof(gm_t4lnf71mruqpt) == 8 && offsetof(gm_t4lnf71mruqpt, f0) == 0 && offsetof(gm_t4lnf71mruqpt, f1) == 8, "layout of `HandlerValue`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; uint32_t v17; gm_tnpifv20irnph v18; uint32_t v19; } f1; } gm_t53at80pfdus3;
typedef struct { gm_th2lqbo77pvsc f0; uint32_t f1; uint8_t f2; uint8_t p3[3]; gm_t1qr0p6kln6tf f3; uint8_t pe[4]; } gm_t8enl5g7b22jb;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t99vmhfllumbh) == 72 && _Alignof(gm_t99vmhfllumbh) == 8 && offsetof(gm_t99vmhfllumbh, f0) == 0 && offsetof(gm_t99vmhfllumbh, f1) == 32 && offsetof(gm_t99vmhfllumbh, f2) == 48 && offsetof(gm_t99vmhfllumbh, f3) == 56, "layout of `Clause`");
_Static_assert(sizeof(gm_t9gtoko04lpgj) == 88 && _Alignof(gm_t9gtoko04lpgj) == 8 && offsetof(gm_t9gtoko04lpgj, f0) == 0 && offsetof(gm_t9gtoko04lpgj, f1) == 8, "layout of `(usize, PendingHandler)`");
_Static_assert(sizeof(gm_t9q8lhljes74c) == 32 && _Alignof(gm_t9q8lhljes74c) == 8 && offsetof(gm_t9q8lhljes74c, f0) == 0 && offsetof(gm_t9q8lhljes74c, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_teseu4tn5o422) == 24 && _Alignof(gm_teseu4tn5o422) == 8 && offsetof(gm_teseu4tn5o422, f0) == 0 && offsetof(gm_teseu4tn5o422, f1) == 16, "layout of `?EffectSet`");
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
_Static_assert(sizeof(gm_tgsvmddj3e85e) == 64 && _Alignof(gm_tgsvmddj3e85e) == 8 && offsetof(gm_tgsvmddj3e85e, f0) == 0 && offsetof(gm_tgsvmddj3e85e, f1) == 8, "layout of `(usize, ParamInfo)`");
_Static_assert(sizeof(gm_tieqmg4s05m8e) == 168 && _Alignof(gm_tieqmg4s05m8e) == 8 && offsetof(gm_tieqmg4s05m8e, f0) == 0 && offsetof(gm_tieqmg4s05m8e, f1) == 40 && offsetof(gm_tieqmg4s05m8e, f2) == 80 && offsetof(gm_tieqmg4s05m8e, f3) == 120 && offsetof(gm_tieqmg4s05m8e, f4) == 160, "layout of `WithHandlers`");
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
_Static_assert(sizeof(gm_tj44oivvogvtl) == 40 && _Alignof(gm_tj44oivvogvtl) == 8 && offsetof(gm_tj44oivvogvtl, f0) == 0 && offsetof(gm_tj44oivvogvtl, f1) == 24, "layout of `Performed`");
_Static_assert(sizeof(gm_tj8m6gmlgjilo) == 64 && _Alignof(gm_tj8m6gmlgjilo) == 8 && offsetof(gm_tj8m6gmlgjilo, f0) == 0 && offsetof(gm_tj8m6gmlgjilo, f1) == 56, "layout of `?ParamInfo`");
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
typedef struct { gm_tuanp0jbrlb6j f0; uint8_t f1; uint8_t pe[7]; } gm_tjvtgq0p0sehv;
_Static_assert(sizeof(gm_tme3qhp89m2de) == 72 && _Alignof(gm_tme3qhp89m2de) == 8 && offsetof(gm_tme3qhp89m2de, f0) == 0 && offsetof(gm_tme3qhp89m2de, f1) == 24 && offsetof(gm_tme3qhp89m2de, f2) == 32 && offsetof(gm_tme3qhp89m2de, f3) == 48 && offsetof(gm_tme3qhp89m2de, f4) == 64, "layout of `HandlerDeclInfo`");
typedef struct { gm_tbci5ospk5nnn f0; gm_tbci5ospk5nnn f1; } gm_tngtuiuskn938;
_Static_assert(sizeof(gm_tqetrgo0q24b5) == 48 && _Alignof(gm_tqetrgo0q24b5) == 8 && offsetof(gm_tqetrgo0q24b5, f0) == 0 && offsetof(gm_tqetrgo0q24b5, f1) == 40, "layout of `?List(usize)`");
_Static_assert(sizeof(gm_tqu3m2l3n8mnc) == 32 && _Alignof(gm_tqu3m2l3n8mnc) == 8 && offsetof(gm_tqu3m2l3n8mnc, f0) == 0 && offsetof(gm_tqu3m2l3n8mnc, f1) == 24, "layout of `?FnInstance`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
typedef struct { gm_tddtjfggdat0d f0; uint8_t f1; uint8_t pe[7]; } gm_tt775pork2bs8;
_Static_assert(sizeof(gm_tuanp0jbrlb6j) == 32 && _Alignof(gm_tuanp0jbrlb6j) == 8 && offsetof(gm_tuanp0jbrlb6j, f0) == 0 && offsetof(gm_tuanp0jbrlb6j, f1) == 24, "layout of `ForLabel`");
_Static_assert(sizeof(gm_tuqc9k0g5qf5e) == 24 && _Alignof(gm_tuqc9k0g5qf5e) == 8 && offsetof(gm_tuqc9k0g5qf5e, f0) == 0 && offsetof(gm_tuqc9k0g5qf5e, f1) == 16, "layout of `?(cont: ^Expr, r: Ty)`");
_Static_assert(sizeof(gm_t53at80pfdus3) == 56 && _Alignof(gm_t53at80pfdus3) == 8 && offsetof(gm_t53at80pfdus3, f0) == 0 && offsetof(gm_t53at80pfdus3, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_t8enl5g7b22jb) == 48 && _Alignof(gm_t8enl5g7b22jb) == 8 && offsetof(gm_t8enl5g7b22jb, f0) == 0 && offsetof(gm_t8enl5g7b22jb, f1) == 24 && offsetof(gm_t8enl5g7b22jb, f2) == 28 && offsetof(gm_t8enl5g7b22jb, f3) == 32, "layout of `LabelInfo`");
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
typedef struct { gm_t8enl5g7b22jb f0; uint8_t f1; uint8_t pe[7]; } gm_te5gbhu3us3k4;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tjmgfr376jbv2 v11; void * v12; gm_t3mf58gv9kf3n v13; void * v14; gm_tlljg61a2ctgq v15; gm_t3mf58gv9kf3n v16; gm_tao63pk3r18v5 v17; gm_tioie2ju3q4ul v18; gm_tupk62cr6lbdu v19; void * v20; gm_tgtub0v94d5u5 v21; gm_tgtub0v94d5u5 v22; gm_tgtub0v94d5u5 v23; gm_t3mf58gv9kf3n v24; gm_t3mf58gv9kf3n v25; void * v26; void * v27; void * v28; void * v29; void * v30; gm_tpe1hv3fekn05 v31; void * v32; void * v33; gm_tibupt4dmcqai v34; void * v35; void * v36; void * v37; void * v38; void * v39; gm_t79rbdv4rafe5 v40; void * v41; gm_tchr52g0ema53 v42; gm_t1s75i08qtptd v43; gm_t3mf58gv9kf3n v44; gm_tet9guhev5r4u v45; } f1; } gm_tgred596vnmpr;
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_tjvtgq0p0sehv) == 40 && _Alignof(gm_tjvtgq0p0sehv) == 8 && offsetof(gm_tjvtgq0p0sehv, f0) == 0 && offsetof(gm_tjvtgq0p0sehv, f1) == 32, "layout of `?ForLabel`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; gm_tngtuiuskn938 v1; uint8_t v2; } f1; } gm_tkhefsnf04npe;
_Static_assert(sizeof(gm_tngtuiuskn938) == 96 && _Alignof(gm_tngtuiuskn938) == 8 && offsetof(gm_tngtuiuskn938, f0) == 0 && offsetof(gm_tngtuiuskn938, f1) == 48, "layout of `Rat`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t9805qtonbsag f1; gm_t9805qtonbsag f2; gm_tkn42u7na3t81 f3; uint8_t p4[4]; gm_tjvtgq0p0sehv f4; gm_tkn42u7na3t81 f5; gm_tqu3m2l3n8mnc f6; } gm_tnqmlaad6uchl;
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
_Static_assert(sizeof(gm_tt775pork2bs8) == 56 && _Alignof(gm_tt775pork2bs8) == 8 && offsetof(gm_tt775pork2bs8, f0) == 0 && offsetof(gm_tt775pork2bs8, f1) == 48, "layout of `?FnTy`");
typedef struct { gm_tnqmlaad6uchl f0; uint8_t f1; uint8_t pe[7]; } gm_t403eokj7ifg9;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tgred596vnmpr f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t5si4verbkncp;
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tkhefsnf04npe v1; uint32_t v2; gm_ts78ca2amthgu v3; gm_t88rcucg1b7uk v4; } f1; } gm_ta6d02vm4prht;
_Static_assert(sizeof(gm_te5gbhu3us3k4) == 56 && _Alignof(gm_te5gbhu3us3k4) == 8 && offsetof(gm_te5gbhu3us3k4, f0) == 0 && offsetof(gm_te5gbhu3us3k4, f1) == 48, "layout of `?LabelInfo`");
_Static_assert(sizeof(gm_tgred596vnmpr) == 72 && _Alignof(gm_tgred596vnmpr) == 8 && offsetof(gm_tgred596vnmpr, f0) == 0 && offsetof(gm_tgred596vnmpr, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_tkhefsnf04npe) == 104 && _Alignof(gm_tkhefsnf04npe) == 8 && offsetof(gm_tkhefsnf04npe, f0) == 0 && offsetof(gm_tkhefsnf04npe, f1) == 8, "layout of `Untyped`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tkn42u7na3t81 v8; gm_t88rcucg1b7uk v9; gm_t3rcjibl8kkg4 v10; gm_t08olq97rscn3 v11; uint32_t v12; gm_tcc1rq4n1avb2 v13; gm_t3877pk7lv748 v14; void * v15; gm_tbl8il92l97ut v16; gm_tlcl4u558l6p5 v17; gm_tao63pk3r18v5 v18; void * v19; void * v20; void * v21; void * v22; uint32_t v23; uint32_t v24; uint32_t v25; gm_t8ghgl2jj0qha v26; gm_trl9d7m1k5lbd v27; gm_ta612fil812pm v28; gm_t8jsc4n9vp2ib v29; gm_t9q8lhljes74c v30; gm_to76jli3bqddq v31; gm_b16_8 v32; gm_b16_8 v33; void * v34; gm_ttggq7ng4kp3p v35; void * v36; gm_tsplfr33dsvji v37; gm_t3dcoc7077t1q v38; gm_t083kd7b1kkag v39; gm_tlcl4u558l6p5 v40; gm_tkaapcii86udk v41; gm_tlcl4u558l6p5 v42; void * v43; gm_trl2khmuphncd v44; gm_t710lsrq1m8gk v45; gm_teo9d4mncjfdu v46; gm_te9hrk0u35rev v47; gm_ttggq7ng4kp3p v48; void * v49; gm_t3mf58gv9kf3n v50; void * v51; void * v52; void * v53; void * v54; gm_tandvbt63uk7n v55; gm_t710lsrq1m8gk v56; } f1; } gm_tmun1frmr8p8u;
_Static_assert(sizeof(gm_tnqmlaad6uchl) == 112 && _Alignof(gm_tnqmlaad6uchl) == 8 && offsetof(gm_tnqmlaad6uchl, f0) == 0 && offsetof(gm_tnqmlaad6uchl, f1) == 4 && offsetof(gm_tnqmlaad6uchl, f2) == 12 && offsetof(gm_tnqmlaad6uchl, f3) == 20 && offsetof(gm_tnqmlaad6uchl, f4) == 32 && offsetof(gm_tnqmlaad6uchl, f5) == 72 && offsetof(gm_tnqmlaad6uchl, f6) == 80, "layout of `ClauseInfo`");
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
_Static_assert(sizeof(gm_t403eokj7ifg9) == 120 && _Alignof(gm_t403eokj7ifg9) == 8 && offsetof(gm_t403eokj7ifg9, f0) == 0 && offsetof(gm_t403eokj7ifg9, f1) == 112, "layout of `?ClauseInfo`");
_Static_assert(sizeof(gm_t5si4verbkncp) == 96 && _Alignof(gm_t5si4verbkncp) == 8 && offsetof(gm_t5si4verbkncp, f0) == 0 && offsetof(gm_t5si4verbkncp, f1) == 8 && offsetof(gm_t5si4verbkncp, f2) == 80, "layout of `Expr`");
_Static_assert(sizeof(gm_ta6d02vm4prht) == 112 && _Alignof(gm_ta6d02vm4prht) == 8 && offsetof(gm_ta6d02vm4prht, f0) == 0 && offsetof(gm_ta6d02vm4prht, f1) == 8, "layout of `LocalBinding`");
typedef struct { uint64_t f0; gm_t5si4verbkncp f1; } gm_ta74l48cll4ro;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tmun1frmr8p8u f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_th7vjdre624ls;
typedef struct { gm_trqfvmjtt4sij f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; uint32_t f5; uint8_t f6; uint8_t p7[3]; uint64_t f7; gm_t9805qtonbsag f8; uint8_t f9; uint8_t f10; uint8_t p11[2]; gm_tkn42u7na3t81 f11; uint8_t p12[4]; gm_t403eokj7ifg9 f12; gm_trqfvmjtt4sij f13; gm_trqfvmjtt4sij f14; } gm_tjhr0bdm69ios;
typedef struct { gm_t08olq97rscn3 f0; gm_t5si4verbkncp f1; } gm_tjtk8h3nu7tan;
_Static_assert(sizeof(gm_tmun1frmr8p8u) == 64 && _Alignof(gm_tmun1frmr8p8u) == 8 && offsetof(gm_tmun1frmr8p8u, f0) == 0 && offsetof(gm_tmun1frmr8p8u, f1) == 8, "layout of `ExprKind`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t5si4verbkncp v0; gm_tjtk8h3nu7tan v1; gm_t5si4verbkncp v2; } f1; } gm_t7gks08e82ne4;
_Static_assert(sizeof(gm_ta74l48cll4ro) == 104 && _Alignof(gm_ta74l48cll4ro) == 8 && offsetof(gm_ta74l48cll4ro, f0) == 0 && offsetof(gm_ta74l48cll4ro, f1) == 8, "layout of `(usize, Expr)`");
typedef struct { gm_tjhr0bdm69ios f0; uint8_t f1; uint8_t pe[7]; } gm_ta7fvse6v13pf;
_Static_assert(sizeof(gm_th7vjdre624ls) == 88 && _Alignof(gm_th7vjdre624ls) == 8 && offsetof(gm_th7vjdre624ls, f0) == 0 && offsetof(gm_th7vjdre624ls, f1) == 8 && offsetof(gm_th7vjdre624ls, f2) == 72, "layout of `Expr`");
_Static_assert(sizeof(gm_tjhr0bdm69ios) == 384 && _Alignof(gm_tjhr0bdm69ios) == 8 && offsetof(gm_tjhr0bdm69ios, f0) == 0 && offsetof(gm_tjhr0bdm69ios, f1) == 40 && offsetof(gm_tjhr0bdm69ios, f2) == 48 && offsetof(gm_tjhr0bdm69ios, f3) == 64 && offsetof(gm_tjhr0bdm69ios, f4) == 104 && offsetof(gm_tjhr0bdm69ios, f5) == 144 && offsetof(gm_tjhr0bdm69ios, f6) == 148 && offsetof(gm_tjhr0bdm69ios, f7) == 152 && offsetof(gm_tjhr0bdm69ios, f8) == 160 && offsetof(gm_tjhr0bdm69ios, f9) == 168 && offsetof(gm_tjhr0bdm69ios, f10) == 169 && offsetof(gm_tjhr0bdm69ios, f11) == 172 && offsetof(gm_tjhr0bdm69ios, f12) == 184 && offsetof(gm_tjhr0bdm69ios, f13) == 304 && offsetof(gm_tjhr0bdm69ios, f14) == 344, "layout of `Frame`");
_Static_assert(sizeof(gm_tjtk8h3nu7tan) == 128 && _Alignof(gm_tjtk8h3nu7tan) == 8 && offsetof(gm_tjtk8h3nu7tan, f0) == 0 && offsetof(gm_tjtk8h3nu7tan, f1) == 32, "layout of `(name: Ident, value: Expr)`");
_Static_assert(sizeof(gm_t7gks08e82ne4) == 136 && _Alignof(gm_t7gks08e82ne4) == 8 && offsetof(gm_t7gks08e82ne4, f0) == 0 && offsetof(gm_t7gks08e82ne4, f1) == 8, "layout of `ArgKind`");
_Static_assert(sizeof(gm_ta7fvse6v13pf) == 392 && _Alignof(gm_ta7fvse6v13pf) == 8 && offsetof(gm_ta7fvse6v13pf, f0) == 0 && offsetof(gm_ta7fvse6v13pf, f1) == 384, "layout of `?Frame`");
typedef struct { gm_t7gks08e82ne4 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tghiimnea794m;
_Static_assert(sizeof(gm_tghiimnea794m) == 152 && _Alignof(gm_tghiimnea794m) == 8 && offsetof(gm_tghiimnea794m, f0) == 0 && offsetof(gm_tghiimnea794m, f1) == 136, "layout of `Arg`");
struct gm_fr_add_note_46v502s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_cancel_call_ta1t2g9 {
    gm_frame h;
    void * ret;
};
struct gm_fr_check_handled_coincidenc_10aiigb {
    gm_frame h;
    gm_tj44oivvogvtl l5; /* p */
    gm_b0_1 ret;
};
struct gm_fr_check_one_handler_euhh29f {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_check_pending_handler_l4msk6j {
    gm_frame h;
    gm_tkhl5gcodu1a6 l7; /* x */
    gm_tkhl5gcodu1a6 l9; /* p */
    gm_trqfvmjtt4sij l10; /* frames */
    gm_tjhr0bdm69ios l11; /* f */
    gm_trqfvmjtt4sij l13; /* hidden_scopes */
    gm_trqfvmjtt4sij l14; /* hidden_depths */
    gm_trqfvmjtt4sij l15; /* hidden_tails */
    gm_trqfvmjtt4sij l21; /* tail */
    gm_trqfvmjtt4sij l22; /* hidden_consts */
    gm_trqfvmjtt4sij l24; /* hidden_labels */
    gm_trqfvmjtt4sij l26; /* hidden_handled */
    gm_tj44oivvogvtl l31; /* x */
    gm_tjhr0bdm69ios l35; /* f */
    gm_tjhr0bdm69ios l36; /* outer */
    gm_b0_1 ret;
};
struct gm_fr_check_pending_handlers_o_sunakri {
    gm_frame h;
    gm_tkhl5gcodu1a6 l6; /* p */
    gm_b0_1 ret;
};
struct gm_fr_clause_body_93ierdg {
    gm_frame h;
    void * ret;
};
struct gm_fr_clause_fn_qrr198q {
    gm_frame h;
    gm_tnqmlaad6uchl l4; /* info */
    gm_tk9n3vlila9qg l8; /* frame */
    uint32_t ret;
};
struct gm_fr_clause_signature_9v4rkv8 {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* params */
    gm_t5v0c8ia6a5mo l7; /* p */
    gm_t5v0c8ia6a5mo l9; /* p */
    gm_tep2drsl9408b ret;
};
struct gm_fr_clause_value_tpeb80m {
    gm_frame h;
    gm_t79rbdv4rafe5 l5; /* b */
    void * ret;
};
struct gm_fr_cont_operand_i35ab8d {
    gm_frame h;
    gm_tuqc9k0g5qf5e ret;
};
struct gm_fr_declare_clause_params_7bqbscg {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* ids */
    gm_t5v0c8ia6a5mo l7; /* p */
    gm_b16_8 ret;
};
struct gm_fr_default_clause_fn_pe563p0 {
    gm_frame h;
    gm_tnqmlaad6uchl l5; /* info */
    gm_tk9n3vlila9qg l11; /* frame */
    uint32_t ret;
};
struct gm_fr_default_clause_params_s132h0h {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* ids */
    gm_t5v0c8ia6a5mo l6; /* p */
    gm_b16_8 ret;
};
struct gm_fr_default_clause_value_9dh5kam {
    gm_frame h;
    void * ret;
};
struct gm_fr_depth_fr7pn6n {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_effect_name_prpp0ip {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_emit_dph5v1e {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* d */
    gm_b0_1 ret;
};
struct gm_fr_empty_effects_r0iv3pv {
    gm_frame h;
    gm_tnpifv20irnph ret;
};
struct gm_fr_empty_slice_3g747ka {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_73v4ttb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_7athnlt {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_92arfe8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_c3qnk0a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_f6g91fe {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fdfu2r0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_g3tddrb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_g3tddrb_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_gbnq8as {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_he774nl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_jvoelso {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lgqbbc4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lio7tu0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_p5lo8ed_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_qlbp545 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_r81t436 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_u0hn964 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_v0dtga2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vhibpt8 {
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
struct gm_fr_extend_43vto3v {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_5b5kjjl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_717snqd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_74ac4hb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_7hs67uj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_ehh2367 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_oe972vj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fiber_intrinsic_os7v2ur {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* positional */
    gm_tghiimnea794m l7; /* a */
    gm_t5si4verbkncp l8; /* e */
    gm_tt775pork2bs8 l12; /* sig */
    gm_tddtjfggdat0d l13; /* g */
    gm_tddtjfggdat0d l14; /* fsig */
    gm_trqfvmjtt4sij l19; /* rest */
    gm_tnqmlaad6uchl l24; /* c */
    gm_trqfvmjtt4sij l27; /* vals */
    void * ret;
};
struct gm_fr_find_clause_ar0ta3q {
    gm_frame h;
    void * ret;
};
struct gm_fr_format_2leeume {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_2mhmjlj {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_2ommnur {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_57ql46i {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_5ef4l11 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_6vl27bk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_74vh99o {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_beqekat {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_fskpepf {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_i0hivvb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_jb19283 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_jlltf8b {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_jtr5odb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_kvhj8q4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_m9jsuj4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pbrbg1u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pskrfl8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ql3u2no {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_rd4d2vn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_sgnhhmi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_tv3i6qj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vc10pth {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_handler_clauses_mvttmfg {
    gm_frame h;
    gm_tammvh1iespi3 l6; /* info */
    gm_trqfvmjtt4sij l7; /* clauses */
    gm_t4tm0650nn5to l10; /* o */
    gm_tnqmlaad6uchl l13; /* info_ */
    gm_b0_1 ret;
};
struct gm_fr_handler_lit_u1lbff2 {
    gm_frame h;
    void * ret;
};
struct gm_fr_handler_literal_avosuha {
    gm_frame h;
    void * ret;
};
struct gm_fr_has_infer_3o82a0b {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_in_ctl_clause_f2fv82c {
    gm_frame h;
    gm_tnqmlaad6uchl l1; /* c */
    uint8_t ret;
};
struct gm_fr_installed_decls_2qshh8f {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* chosen */
    gm_b16_8 ret;
};
struct gm_fr_int_ci6airg {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_unit_n83ttnb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_t53at80pfdus3 ret;
};
struct gm_fr_list_084fcd6 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_1jabh22 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_5dhgg4i {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_7mlcud7 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_af74s0q {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_fs7kvfg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_fu87ckm {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_g3vmkan_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_lgereu6 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_p0pjtrh {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_t7903ef {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vp1djv1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vp1djv1_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mk_9bc97fd {
    gm_frame h;
    gm_tmun1frmr8p8u l1; /* kind */
    void * ret;
};
struct gm_fr_never_ty_b949mgo {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_new_handler_literal_bv98g00 {
    gm_frame h;
    gm_tammvh1iespi3 l3; /* info */
    gm_t99vmhfllumbh l7; /* c */
    gm_t4tm0650nn5to l11; /* o */
    gm_t99vmhfllumbh l15; /* d */
    gm_t9805qtonbsag ret;
};
struct gm_fr_note_near_misses_hr4e2cd {
    gm_frame h;
    gm_tj44oivvogvtl l5; /* p */
    gm_b0_1 ret;
};
struct gm_fr_pending_handler_literal_3hqdgg4 {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* lens */
    gm_trqfvmjtt4sij l7; /* sc */
    void * ret;
};
struct gm_fr_pop_570g79n {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_pop_dt2bd2s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* x */
    gm_tqetrgo0q24b5 ret;
};
struct gm_fr_pop_f3uajlg_2 {
    gm_frame h;
    gm_tjhr0bdm69ios l2; /* x */
    gm_ta7fvse6v13pf ret;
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
struct gm_fr_pop_suovrtr {
    gm_frame h;
    gm_td8hfgklo8dil ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_ptr_t1h2m2d {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_push_0mk7udh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_26bmlpd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_3onuaru {
    gm_frame h;
    gm_tj44oivvogvtl l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_8h1r7s6_2 {
    gm_frame h;
    gm_tjhr0bdm69ios l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_8quniiv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_bu0mlkm {
    gm_frame h;
    gm_t1cs2fjnrqap1 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_d1r4h19 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_d943vgp {
    gm_frame h;
    gm_t5si4verbkncp l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_d943vgp_2 {
    gm_frame h;
    gm_th7vjdre624ls l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_f4l3f1p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_f5fsh94 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_gi2g734 {
    gm_frame h;
    gm_tkhl5gcodu1a6 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_jd7smj6 {
    gm_frame h;
    gm_tl93vjpcesj48 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_o8u01sh {
    gm_frame h;
    gm_t5v0c8ia6a5mo l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_ucgmlo2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_v83fn9o {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_5jip0id {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_61fb705 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_61fb705_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_78ppoki {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_7sj41hq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_83g20im {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_850bd8k {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_8l7j2k6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_8mal8et {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_efufsip {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_emhp9ia {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_k4j2gj3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_kqobl40 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_m244brh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_nmm6h5f {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_r51vrc8_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_rtkd3qo {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_s9eh08e {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_sqitcho {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_v0p8ic9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_remove_handled_performs_uvibbqm {
    gm_frame h;
    gm_tj44oivvogvtl l6; /* p */
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_unnamed_installs_opefpek {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* names */
    gm_t4gut2c9fj1kt l9; /* d */
    gm_b0_1 ret;
};
struct gm_fr_restore_scope_edqq1v8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_resume_expr_l33thg3 {
    gm_frame h;
    void * ret;
};
struct gm_fr_shield_2k6eclc {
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
struct gm_fr_show_ref_aqt1t7c {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_slice_5dt9121 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_swap_frame_4j63sdr {
    gm_frame h;
    gm_tjhr0bdm69ios l1; /* f */
    gm_tjhr0bdm69ios l2; /* out */
    gm_tjhr0bdm69ios ret;
};
struct gm_fr_truncate_36vf02g {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_7aasjoi {
    gm_frame h;
    gm_b0_1 ret;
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
struct gm_fr_truncate_eoppkeo {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_itj4ge7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_k0voaim {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_upeumbt {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unit_ohk62mc {
    gm_frame h;
    void * ret;
};
struct gm_fr_with_breaks_19nlbuk {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* breaks */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_with_expr_vi78dtj {
    gm_frame h;
    gm_tieqmg4s05m8e l8; /* hs */
    gm_trqfvmjtt4sij l17; /* breaks */
    void * ret;
};
struct gm_fr_with_handlers_2dg7aho {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* values */
    gm_trqfvmjtt4sij l5; /* handled */
    gm_trqfvmjtt4sij l6; /* literal_ids */
    gm_trqfvmjtt4sij l7; /* decl_ids */
    gm_t5si4verbkncp l12; /* h */
    gm_t4gut2c9fj1kt l23; /* d */
    gm_tme3qhp89m2de l28; /* info */
    gm_trqfvmjtt4sij l30; /* effs */
    gm_tieqmg4s05m8e ret;
};
struct gm_fr_with_stack_9rur454 {
    gm_frame h;
    gm_t4tm0650nn5to l10; /* o */
    void * ret;
};
struct gm_fr_wraps_into_ai7p8lg {
    gm_frame h;
    uint8_t ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_block_expected_bv4ukm2(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_tkn42u7na3t81 a3);
__attribute__((aligned(4))) void * gm_f_cancel_call_ta1t2g9(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_handled_coincidenc_10aiigb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_one_handler_euhh29f(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_pending_handler_l4msk6j(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_pending_handlers_o_sunakri(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_clause_body_93ierdg(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) uint32_t gm_f_clause_fn_qrr198q(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_t88rcucg1b7uk a3, const void * a4);
__attribute__((aligned(4))) void gm_f_clause_signature_9v4rkv8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_clause_value_tpeb80m(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) int32_t gm_f_cmp_ref_8ntrqll(void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_cont_operand_i35ab8d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_3l5mhoj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_declare_clause_params_7bqbscg(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void * gm_f_declare_temps_a7fc14v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) uint32_t gm_f_default_clause_fn_pe563p0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3, gm_t88rcucg1b7uk a4, const void * a5, void * a6, uint64_t a7);
__attribute__((aligned(4))) gm_b16_8 gm_f_default_clause_params_s132h0h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_default_clause_value_9dh5kam(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void * gm_f_default_value_lo723gi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) uint32_t gm_f_depth_fr7pn6n(void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_effect_map_b2f0sd4(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_effect_name_prpp0ip(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_effect_ref_6sjtehp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_effect_set_vtcpipr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_empty_effects_r0iv3pv(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3g747ka(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7athnlt(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_92arfe8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_c3qnk0a(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_f6g91fe(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fdfu2r0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_gbnq8as(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_he774nl(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jvoelso(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lgqbbc4(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lio7tu0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_p5lo8ed_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qlbp545(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r81t436(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_u0hn964(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_v0dtga2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vhibpt8(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_enter_fn_vo5kel1(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t88rcucg1b7uk a2, gm_tnpifv20irnph a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_exit_fn_kj6vbu8(void *gm_out, void * a0);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_43vto3v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_5b5kjjl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_717snqd(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_74ac4hb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ehh2367(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_oe972vj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_fiber_intrinsic_os7v2ur(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_find_clause_ar0ta3q(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2kt92vg(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2leeume(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2mhmjlj(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2ommnur(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_57ql46i(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5ef4l11(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6vl27bk(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_74vh99o(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_beqekat(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_dq39vq2(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fskpepf(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i0hivvb(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jb19283(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jlltf8b(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jtr5odb(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kvhj8q4(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_m9jsuj4(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pbrbg1u(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pskrfl8(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ql3u2no(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rd4d2vn(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sgnhhmi(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tv3i6qj(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vc10pth(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_handler_clauses_mvttmfg(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, gm_tkn42u7na3t81 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_handler_lit_u1lbff2(void * a0);
__attribute__((aligned(4))) void * gm_f_handler_literal_avosuha(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_handlers_of_type_5gareb4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint8_t gm_f_has_infer_3o82a0b(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_in_ctl_clause_f2fv82c(void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_installed_decls_2qshh8f(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tnpifv20irnph a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_n83ttnb(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_084fcd6(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_1jabh22(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7mlcud7(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_af74s0q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_fs7kvfg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_fu87ckm(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_g3vmkan_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_lgereu6(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_p0pjtrh(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_t7903ef(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint8_t gm_f_may_coincide_f6v7r98(void * a0, void * a1, void * a2);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_never_ty_b949mgo(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_new_handler_literal_bv98g00(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint32_t gm_f_new_label_3207tcb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2, gm_t1qr0p6kln6tf a3);
__attribute__((aligned(4))) uint32_t gm_f_new_local_003h9es(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) uint32_t gm_f_new_nested_fn_r5u4ioo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3, uint64_t a4, gm_b16_8 a5, gm_t88rcucg1b7uk a6, gm_tnpifv20irnph a7);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_note_near_misses_hr4e2cd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void * gm_f_pending_handler_literal_3hqdgg4(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_t9805qtonbsag gm_f_pop_570g79n(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_dt2bd2s(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_f3uajlg_2(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_ruvva9t(void *gm_out, void * a0);
inline __attribute__((aligned(4))) void gm_f_pop_scope_g5j7o4e(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_suovrtr(void *gm_out, void * a0);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_ptr_t1h2m2d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_26bmlpd(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3onuaru(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_8h1r7s6_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_8quniiv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bu0mlkm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d1r4h19(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f4l3f1p(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f5fsh94(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_gi2g734(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_jd7smj6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o8u01sh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_scope_mu7j3lg(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_v83fn9o(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_record_effects_0eel5vu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5jip0id(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_78ppoki(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7sj41hq(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_83g20im(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_850bd8k(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8l7j2k6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8mal8et(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_efufsip(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_emhp9ia(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_kqobl40(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_m244brh(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_nmm6h5f(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_r51vrc8_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_rtkd3qo(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_s9eh08e(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_sqitcho(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_remove_5pvnsnk(void *gm_out, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_remove_handled_performs_uvibbqm(void * a0, uint64_t a1, uint64_t a2, gm_b16_8 a3, uint8_t a4);
__attribute__((aligned(4))) void gm_f_remove_v59hrnl(void *gm_out, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_remove_vrfdutr(void *gm_out, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_report_unnamed_installs_opefpek(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_resolve_effect_list_uhjlh6o(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_resolve_effect_ref_bggirs2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_restore_scope_edqq1v8(void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_resume_expr_l33thg3(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_settle_h9ikvs5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_shield_2k6eclc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_subst_a2s1mb3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_swap_frame_4j63sdr(void *gm_out, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_truncate_36vf02g(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_7aasjoi(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_7r782uc(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_daelje0(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_dsb08pk(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_eoppkeo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_itj4ge7(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_k0voaim(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_upeumbt(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_unify_t2qjv2p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void * gm_f_unit_ohk62mc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) void gm_f_with_breaks_19nlbuk(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2);
__attribute__((aligned(4))) void * gm_f_with_expr_vi78dtj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_tkn42u7na3t81 a3);
__attribute__((aligned(4))) void gm_f_with_handlers_2dg7aho(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) void * gm_f_with_stack_9rur454(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_wraps_into_ai7p8lg(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
extern uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
extern uint8_t gm_kqo3mlkd8q1[40] __attribute__((aligned(8)));
extern const uint8_t gm_s0jbakoflqfkm[2];
extern const uint8_t gm_s0m0qaokk51g0[4];
extern const uint8_t gm_s2o9ogopuec6c[108];
extern const uint8_t gm_s5hmldklohj31[36];
extern const uint8_t gm_s5m5egkp3rutu[118];
extern const uint8_t gm_s5v9muv1jh89m[75];
extern const uint8_t gm_s7bj0qegifs5j[64];
extern const uint8_t gm_s7oeg458clh6b[51];
extern const uint8_t gm_s8075t766i1f0[50];
extern const uint8_t gm_s82i64ms8kog2[94];
extern const uint8_t gm_s8l22p9l388io[67];
extern const uint8_t gm_sbn0999b7p1ph[83];
extern const uint8_t gm_sd54gq3ia7sgl[41];
extern const uint8_t gm_sd66vi8qjocp9[5];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfljf7mvjr19m[106];
extern const uint8_t gm_sg0bl57kiha8j[27];
extern const uint8_t gm_sh5prd89hpoup[85];
extern const uint8_t gm_sj9kuut55po7f[46];
extern const uint8_t gm_sjnu6spl5smv6[107];
extern const uint8_t gm_slndbheqo8rt3[16];
extern const uint8_t gm_smoi1nh7b1b6o[65];
extern const uint8_t gm_sn6sqlran7h3r[7];
extern const uint8_t gm_snhr0nlm0epj5[60];
extern const uint8_t gm_snsq190kog2e4[60];
extern const uint8_t gm_sos40igebm3f3[68];
extern const uint8_t gm_spn26bfbaqp3j[32];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src276s8986o4r3[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcn0mgmph5u0oo[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_ss54u8us11c4v[42];
extern const uint8_t gm_sslt859lt3e1p[32];
extern const uint8_t gm_ssn0mcgg0ff1i[75];
extern const uint8_t gm_st984in2akmmc[43];
extern const uint8_t gm_staavgn0someg[56];
extern const uint8_t gm_surt6bemh510v[31];
extern const uint8_t gm_svhrunnoq17se[51];
extern const gm_tmpl gm_tpl04hr2npsr626;
extern const gm_tmpl gm_tpl1o2hk14gjjj0;
extern const gm_tmpl gm_tpl1uf3f46uq3oj;
extern const gm_tmpl gm_tpl2bm4b6itkmm6;
extern const gm_tmpl gm_tpl3q3m44l3pqqn;
extern const gm_tmpl gm_tpl46u099ch4aa2;
extern const gm_tmpl gm_tpl5m2t8us2v800;
extern const gm_tmpl gm_tpl6hqg4qptvadc;
extern const gm_tmpl gm_tpl6s7ufou2uts6;
extern const gm_tmpl gm_tpl84s3o9ou695u;
extern const gm_tmpl gm_tpl8ibqu193m6kd;
extern const gm_tmpl gm_tpl8nmc259qeh4g;
extern const gm_tmpl gm_tplft4ksaprlqfg;
extern const gm_tmpl gm_tplg7bh9jeid72i;
extern const gm_tmpl gm_tplgl79fs8kklen;
extern const gm_tmpl gm_tplgr8ep9alj0ph;
extern const gm_tmpl gm_tpli7hldrrhg7sr;
extern const gm_tmpl gm_tpljbuiab632ij7;
extern const gm_tmpl gm_tpljrnhpq6u2o61;
extern const gm_tmpl gm_tplmk3amvcsk2gu;
extern const gm_tmpl gm_tplngsd5kcuu6fv;
extern const gm_tmpl gm_tplumuahjb5m8m8;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
    return true;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_add_note_46v502s F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* note */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 80);
    gm_b16_8 t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) void * gm_f_default_clause_value_9dh5kam(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_default_clause_value_9dh5kam F;
    void * gm_l0; /* cx */
    void * gm_l1; /* d */
    uint64_t gm_l2; /* module */
    gm_t88rcucg1b7uk gm_l3; /* ret */
    void * gm_l4; /* body */
    GM_STACK_CHECK(&F, 141u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l2;
    void * t4 = gm_l1;
    gm_t88rcucg1b7uk t5 = gm_l3;
    void * t6 = gm_f_default_value_lo723gi((void *)NULL, cx, NULL, t2, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t6;
    void * t7 = gm_l0;
    void * t8 = gm_l4;
    gm_t88rcucg1b7uk t9 = gm_l3;
    gm_t9qkh0rsooc8d t10;
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)0ULL));
    void * t11 = gm_f_clause_body_93ierdg((void *)NULL, cx, NULL, t7, t8, t10, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t11;
    void * t12 = gm_l0;
    void * t13 = gm_l4;
    void * t14 = gm_f_declare_temps_a7fc14v((void *)NULL, cx, NULL, t12, ((uint64_t)0ULL), t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t14;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_depth_fr7pn6n(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_depth_fr7pn6n F;
    void * gm_l0; /* cx */
    GM_STACK_CHECK_SHALLOW(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((((uint8_t *)t2) + 840) + 8));
    if (!((uint64_t)(t3) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src276s8986o4r3, 554, 40);
    uint32_t t4 = (uint32_t)t3;
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_effect_name_prpp0ip(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_effect_name_prpp0ip F;
    void * gm_l0; /* t */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 216));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 216) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 283, 62);
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t3) + (uintptr_t)t5 * 16));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
    gm_b0_1 t5 = gm_f_push_o4ckdr1((void *)NULL, cx, NULL, t4, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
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
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_empty_effects_r0iv3pv(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_effects_r0iv3pv F;
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_92arfe8();
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)&t2));
    gm_tnpifv20irnph t4;
    GM_ST(gm_b16_8, ((uint8_t *)&t4 + 0), t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3g747ka(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3g747ka F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7athnlt(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_7athnlt F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 128)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_92arfe8(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_92arfe8 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 24)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_c3qnk0a(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_c3qnk0a F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_f6g91fe(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_f6g91fe F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 128)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fdfu2r0(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fdfu2r0 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 80)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_g3tddrb F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 96)));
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
    if (!t3) gm_trap("unwrap of null", gm_srcf5u59b6eh8ac, 97, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_gbnq8as(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_gbnq8as F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_he774nl(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_he774nl F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jvoelso(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_jvoelso F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lgqbbc4(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lgqbbc4 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 24)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lio7tu0(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lio7tu0 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_p5lo8ed_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_p5lo8ed_2 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 384)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qlbp545(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_qlbp545 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r81t436(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_r81t436 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 12)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_u0hn964(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_u0hn964 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_v0dtga2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_v0dtga2 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vhibpt8(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_vhibpt8 F;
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
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_43vto3v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_43vto3v F;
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
        gm_b0_1 t15 = gm_f_regrow_s9eh08e((void *)NULL, cx, NULL, t12, t13, t14);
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
        GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t17 + (uintptr_t)t18 * 40)));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
        gm_b16_8 t26 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t25)), GM_LD(void *, ((uint8_t *)&t26)), GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) * 40);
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
    GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t29 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_5b5kjjl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_5b5kjjl F;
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
        gm_b0_1 t15 = gm_f_regrow_5jip0id((void *)NULL, cx, NULL, t12, t13, t14);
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
        GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t17 + (uintptr_t)t18 * 128)));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
        gm_b16_8 t26 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t25)), GM_LD(void *, ((uint8_t *)&t26)), GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) * 128);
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
    GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t29 + (uintptr_t)((uint64_t)0ULL) * 128)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_717snqd(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_717snqd F;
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
        gm_b0_1 t15 = gm_f_regrow_8mal8et((void *)NULL, cx, NULL, t12, t13, t14);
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
        GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t17 + (uintptr_t)t18 * 48)));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
        gm_b16_8 t26 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t25)), GM_LD(void *, ((uint8_t *)&t26)), GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) * 48);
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
    GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t29 + (uintptr_t)((uint64_t)0ULL) * 48)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_74ac4hb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_74ac4hb F;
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
        gm_b0_1 t15 = gm_f_regrow_m244brh((void *)NULL, cx, NULL, t12, t13, t14);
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
        GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t17 + (uintptr_t)t18 * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
        gm_b16_8 t26 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t25)), GM_LD(void *, ((uint8_t *)&t26)), GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) * 24);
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
    GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t29 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
    uint64_t r7; bool o8 = __builtin_sub_overflow(t5, t6, &r7);
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 98, 8);
    uint64_t t9 = r7;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t11 = (t9 < t10);
    if (t11) {
        void * t12 = gm_l0;
        uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_b16_8 t14 = gm_l1;
        gm_b0_1 t15 = gm_f_regrow_2onqfca((void *)NULL, cx, NULL, t12, t13, t14);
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
        GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t17 + (uintptr_t)t18 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
        gm_b16_8 t26 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t25)), GM_LD(void *, ((uint8_t *)&t26)), GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) * 4);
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
    GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t29 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ehh2367(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_ehh2367 F;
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
        gm_b0_1 t15 = gm_f_regrow_78ppoki((void *)NULL, cx, NULL, t12, t13, t14);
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
        GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t17 + (uintptr_t)t18 * 128)));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
        gm_b16_8 t26 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t25)), GM_LD(void *, ((uint8_t *)&t26)), GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) * 128);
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
    GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t29 + (uintptr_t)((uint64_t)0ULL) * 128)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_oe972vj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_oe972vj F;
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
        gm_b0_1 t15 = gm_f_regrow_efufsip((void *)NULL, cx, NULL, t12, t13, t14);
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
        GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t17 + (uintptr_t)t18 * 40)));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
        gm_b16_8 t26 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t25)), GM_LD(void *, ((uint8_t *)&t26)), GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) * 40);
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
    GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t29 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2leeume(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_2leeume F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_ss54u8us11c4v));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(41));
    gm_b16_8 t3 = gm_f_format_2kt92vg((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tplumuahjb5m8m8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2mhmjlj(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_2mhmjlj F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_ssn0mcgg0ff1i));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(74));
    gm_b16_8 t3 = gm_f_format_dq39vq2((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpljbuiab632ij7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2ommnur(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_2ommnur F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5hmldklohj31));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(35));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl1o2hk14gjjj0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_57ql46i(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_57ql46i F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s7oeg458clh6b));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(50));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl8ibqu193m6kd), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5ef4l11(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_5ef4l11 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sd54gq3ia7sgl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(40));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpljrnhpq6u2o61), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6vl27bk(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_6vl27bk F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sd66vi8qjocp9));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tplngsd5kcuu6fv), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_74vh99o(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_74vh99o F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg0bl57kiha8j));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(26));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl5m2t8us2v800), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_beqekat(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_beqekat F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_staavgn0someg));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(55));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgl79fs8kklen), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fskpepf(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_fskpepf F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_snsq190kog2e4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(59));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl3q3m44l3pqqn), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i0hivvb(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_i0hivvb F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_snhr0nlm0epj5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(59));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl1uf3f46uq3oj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jb19283(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jb19283 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8l22p9l388io));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(66));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6hqg4qptvadc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jlltf8b(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jlltf8b F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s7bj0qegifs5j));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(63));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl84s3o9ou695u), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jtr5odb(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jtr5odb F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_st984in2akmmc));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(42));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl46u099ch4aa2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kvhj8q4(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_kvhj8q4 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_spn26bfbaqp3j));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(31));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl2bm4b6itkmm6), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_m9jsuj4(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_m9jsuj4 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slndbheqo8rt3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tplft4ksaprlqfg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pbrbg1u(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pbrbg1u F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sj9kuut55po7f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(45));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli7hldrrhg7sr), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pskrfl8(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pskrfl8 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjnu6spl5smv6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(106));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl04hr2npsr626), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ql3u2no(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ql3u2no F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_surt6bemh510v));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(30));
    gm_b16_8 t3 = gm_f_format_2kt92vg((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tplgr8ep9alj0ph), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rd4d2vn(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_rd4d2vn F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2o9ogopuec6c));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(107));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl8nmc259qeh4g), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sgnhhmi(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_sgnhhmi F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5m5egkp3rutu));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(117));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplmk3amvcsk2gu), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tv3i6qj(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_tv3i6qj F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8075t766i1f0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(49));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplg7bh9jeid72i), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vc10pth(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_vc10pth F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5v9muv1jh89m));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(74));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6s7ufou2uts6), t3);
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_infer_3o82a0b(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_infer_3o82a0b F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 45u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 40));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 40) + 8));
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 252, 57);
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t3) + (uintptr_t)t5 * 1));
    uint8_t t7 = (uint8_t)(t6 & ((uint8_t)2ULL));
    uint8_t t8 = (!(t7 == ((uint8_t)0ULL)));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2) {
    struct gm_fr_int_ci6airg F;
    void * gm_l0; /* t */
    uint8_t gm_l1; /* signed */
    uint16_t gm_l2; /* bits */
    GM_STACK_CHECK(&F, 94u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint8_t t3 = gm_l1;
    uint16_t t4 = gm_l2;
    gm_tjcj4j2gbh6c8 t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), t3);
    GM_ST(uint16_t, ((uint8_t *)&t5 + 2), t4);
    gm_t53at80pfdus3 t6;
    memset(&t6, 0, sizeof t6);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0ULL));
    GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t6 + 8), t5);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_n83ttnb(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_unit_n83ttnb F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_b16_8 gm_l2; /* elems */
    GM_STACK_CHECK_SHALLOW(&F, 127u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l3;
    gm_t53at80pfdus3 gm_l4;
    {
        {
            void * t4 = gm_l0;
            gm_t88rcucg1b7uk t5 = gm_l1;
            gm_f_kind_jcnt4hm((void *)&gm_l4, t4, GM_CONV(gm_csguankko4lmhd, t5));
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)12ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
            gm_l2 = t8;
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t10 = ((t9 == ((uint64_t)0ULL)));
            F.ret = t10;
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
    uint8_t t11 = gm_l3;
    F.ret = t11;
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
inline __attribute__((aligned(4))) void gm_f_list_084fcd6(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_084fcd6 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_92arfe8();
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
inline __attribute__((aligned(4))) void gm_f_list_1jabh22(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_1jabh22 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_f6g91fe();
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
inline __attribute__((aligned(4))) void gm_f_list_7mlcud7(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7mlcud7 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_gbnq8as();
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
inline __attribute__((aligned(4))) void gm_f_list_af74s0q(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_af74s0q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_he774nl();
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
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_epvducg F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_5nn7ph0();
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
inline __attribute__((aligned(4))) void gm_f_list_fs7kvfg(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fs7kvfg F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_7athnlt();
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
inline __attribute__((aligned(4))) void gm_f_list_fu87ckm(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fu87ckm F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3g747ka();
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
inline __attribute__((aligned(4))) void gm_f_list_g3vmkan_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_g3vmkan_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_p5lo8ed_2();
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
inline __attribute__((aligned(4))) void gm_f_list_lgereu6(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_lgereu6 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_u0hn964();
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
inline __attribute__((aligned(4))) void gm_f_list_p0pjtrh(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_p0pjtrh F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_qlbp545();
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
inline __attribute__((aligned(4))) void gm_f_list_t7903ef(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_t7903ef F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lio7tu0();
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
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vp1djv1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_g3tddrb();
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
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_mk_9bc97fd F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l2;
    gm_tmun1frmr8p8u t4 = GM_LD(gm_tmun1frmr8p8u, ((uint8_t *)&F.l1));
    gm_th7vjdre624ls t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 84, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_tmun1frmr8p8u, ((uint8_t *)&t5 + 8), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 72), t3);
    void * t6 = gm_f_new_ve8bb01_2((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kqo3mlkd8q1)));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_never_ty_b949mgo(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_never_ty_b949mgo F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t53at80pfdus3 t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)5ULL));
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
    if (o12) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 152, 18);
    uint64_t t13 = r11;
    if ((uintptr_t)t13 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t13, t9, gm_srcrgc9bkquf6nr, 152, 10);
    uint32_t t14 = GM_LD(uint32_t, (((uint8_t *)t8) + (uintptr_t)t13 * 4));
    gm_l2 = t14;
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)t16) + 8));
    uint64_t t19 = gm_l1;
    uint64_t r20; bool o21 = __builtin_sub_overflow(t19, ((uint64_t)1ULL), &r20);
    if (o21) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 153, 26);
    uint64_t t22 = r20;
    uint64_t t23 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t24 = (uintptr_t)t22;
    if (t23 > t24 || t24 > (uintptr_t)t18) gm_trap_slice(t23, t24, t18, gm_srcrgc9bkquf6nr, 153, 15);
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
        if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 152, 18);
        uint64_t t12 = r10;
        if ((uintptr_t)t12 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t12, t8, gm_srcrgc9bkquf6nr, 152, 10);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t12 * 40), 40);
    }
    void * t13 = gm_l0;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, ((uint8_t *)t14));
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)t14) + 8));
    uint64_t t17 = gm_l1;
    uint64_t r18; bool o19 = __builtin_sub_overflow(t17, ((uint64_t)1ULL), &r18);
    if (o19) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 153, 26);
    uint64_t t20 = r18;
    uint64_t t21 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t22 = (uintptr_t)t20;
    if (t21 > t22 || t22 > (uintptr_t)t16) gm_trap_slice(t21, t22, t16, gm_srcrgc9bkquf6nr, 153, 15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_f3uajlg_2(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_f3uajlg_2 F;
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
        memset(&(*(gm_ta7fvse6v13pf *)gm_out), 0, sizeof (*(gm_ta7fvse6v13pf *)gm_out));
        goto gm_fdone;
    }
    {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, ((uint8_t *)t6));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t6) + 8));
        uint64_t t9 = gm_l1;
        uint64_t r10; bool o11 = __builtin_sub_overflow(t9, ((uint64_t)1ULL), &r10);
        if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 152, 18);
        uint64_t t12 = r10;
        if ((uintptr_t)t12 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t12, t8, gm_srcrgc9bkquf6nr, 152, 10);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t12 * 384), 384);
    }
    void * t13 = gm_l0;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, ((uint8_t *)t14));
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)t14) + 8));
    uint64_t t17 = gm_l1;
    uint64_t r18; bool o19 = __builtin_sub_overflow(t17, ((uint64_t)1ULL), &r18);
    if (o19) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 153, 26);
    uint64_t t20 = r18;
    uint64_t t21 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t22 = (uintptr_t)t20;
    if (t21 > t22 || t22 > (uintptr_t)t16) gm_trap_slice(t21, t22, t16, gm_srcrgc9bkquf6nr, 153, 15);
    uint64_t t23 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t24;
    GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t15 + (uintptr_t)((uint64_t)0ULL) * 384)));
    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
    GM_ST(gm_b16_8, ((uint8_t *)t13), t24);
    {
        gm_tjhr0bdm69ios t25 = GM_LD(gm_tjhr0bdm69ios, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ta7fvse6v13pf *)gm_out) + 385, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ta7fvse6v13pf *)gm_out) + 386, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ta7fvse6v13pf *)gm_out) + 388, 0);
        GM_ST(gm_tjhr0bdm69ios, ((uint8_t *)&(*(gm_ta7fvse6v13pf *)gm_out)), t25);
        ((uint8_t *)&(*(gm_ta7fvse6v13pf *)gm_out))[384] = 1;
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
        if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 152, 18);
        uint64_t t12 = r10;
        if ((uintptr_t)t12 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t12, t8, gm_srcrgc9bkquf6nr, 152, 10);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t12 * 48), 48);
    }
    void * t13 = gm_l0;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, ((uint8_t *)t14));
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)t14) + 8));
    uint64_t t17 = gm_l1;
    uint64_t r18; bool o19 = __builtin_sub_overflow(t17, ((uint64_t)1ULL), &r18);
    if (o19) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 153, 26);
    uint64_t t20 = r18;
    uint64_t t21 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t22 = (uintptr_t)t20;
    if (t21 > t22 || t22 > (uintptr_t)t16) gm_trap_slice(t21, t22, t16, gm_srcrgc9bkquf6nr, 153, 15);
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
    void * t5 = (void *)(((uint8_t *)t4) + 400);
    gm_tqetrgo0q24b5 t6;
    gm_f_pop_dt2bd2s((void *)&t6, t5);
    void * t7 = gm_l0;
    void * t8 = (void *)(((uint8_t *)t7) + 880);
    gm_t9805qtonbsag t9 = gm_f_pop_570g79n(t8);
    {
        {
            {
                void * t10 = gm_l0;
                void * t11 = (void *)(((uint8_t *)t10) + 920);
                gm_f_pop_suovrtr((void *)&gm_l2, t11);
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
                void * t14 = GM_LD(void *, (((uint8_t *)t13) + 384));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_suovrtr(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_suovrtr F;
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
        if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 152, 18);
        uint64_t t12 = r10;
        if ((uintptr_t)t12 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t12, t8, gm_srcrgc9bkquf6nr, 152, 10);
        memmove(((uint8_t *)&gm_l2), (((uint8_t *)t7) + (uintptr_t)t12 * 32), 32);
    }
    void * t13 = gm_l0;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, ((uint8_t *)t14));
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)t14) + 8));
    uint64_t t17 = gm_l1;
    uint64_t r18; bool o19 = __builtin_sub_overflow(t17, ((uint64_t)1ULL), &r18);
    if (o19) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 153, 26);
    uint64_t t20 = r18;
    uint64_t t21 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t22 = (uintptr_t)t20;
    if (t21 > t22 || t22 > (uintptr_t)t16) gm_trap_slice(t21, t22, t16, gm_srcrgc9bkquf6nr, 153, 15);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_ptr_t1h2m2d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_ptr_t1h2m2d F;
    void * gm_l0; /* t */
    uint8_t gm_l1; /* is_const */
    gm_t88rcucg1b7uk gm_l2; /* pointee */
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
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)8ULL));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_push_0mk7udh F;
    void * gm_l0; /* l */
    gm_tl874t2atnlh3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_r81t436();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_v0p8ic9((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tl874t2atnlh3 t15 = gm_l1;
    GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t13) + (uintptr_t)t14 * 12), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)1ULL), &r20);
    uint64_t t22 = r20;
    uint64_t t23 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t24;
    GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 12)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_26bmlpd(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_26bmlpd F;
    void * gm_l0; /* l */
    gm_thauogv4l0dc9 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_3g747ka();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_emhp9ia((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 32)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3onuaru(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_3onuaru F;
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
        gm_b16_8 t9 = gm_f_empty_slice_vhibpt8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_s9eh08e((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)&F.l1), 40);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_8h1r7s6_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_8h1r7s6_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_p5lo8ed_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_r51vrc8_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 384), ((uint8_t *)&F.l1), 384);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 384)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_8quniiv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_8quniiv F;
    void * gm_l0; /* l */
    gm_trevnmecc5pjt gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_lgqbbc4();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_83g20im((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)a1), 24);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bu0mlkm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_bu0mlkm F;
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
        gm_b16_8 t9 = gm_f_empty_slice_c3qnk0a();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8l7j2k6((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d1r4h19(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d1r4h19 F;
    void * gm_l0; /* l */
    gm_tiilmfd16v3fc gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_92arfe8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_m244brh((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)&gm_l1), 24);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d943vgp F;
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
        gm_b16_8 t9 = gm_f_empty_slice_g3tddrb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_61fb705((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 96), ((uint8_t *)&F.l1), 96);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 96)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d943vgp_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_g3tddrb_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_61fb705_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 88), ((uint8_t *)&F.l1), 88);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 88)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f4l3f1p(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_f4l3f1p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_gbnq8as();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_rtkd3qo((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f5fsh94(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_f5fsh94 F;
    void * gm_l0; /* l */
    gm_t4lnf71mruqpt gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_qlbp545();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_sqitcho((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 32), ((uint8_t *)&gm_l1), 32);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 32)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_gi2g734(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_gi2g734 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_fdfu2r0();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_850bd8k((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 80)));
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
    uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)1ULL), &r20);
    uint64_t t22 = r20;
    uint64_t t23 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t24;
    GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_jd7smj6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_jd7smj6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_jvoelso();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_kqobl40((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 48), ((uint8_t *)a1), 48);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 48)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o8u01sh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_o8u01sh F;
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
        gm_b16_8 t9 = gm_f_empty_slice_he774nl();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_7sj41hq((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 56), ((uint8_t *)&F.l1), 56);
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
    uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)1ULL), &r20);
    uint64_t t22 = r20;
    uint64_t t23 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t24;
    GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 8)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_v83fn9o(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_v83fn9o F;
    void * gm_l0; /* l */
    gm_tekl8c9g34a9k gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_v0dtga2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_nmm6h5f((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 32)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5jip0id(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5jip0id F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)128ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_61fb705 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)96ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_61fb705_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)88ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_78ppoki(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_78ppoki F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)128ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7sj41hq(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_7sj41hq F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_83g20im(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_83g20im F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_850bd8k(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_850bd8k F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)80ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8l7j2k6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8l7j2k6 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8mal8et(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8mal8et F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_efufsip(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_efufsip F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_emhp9ia(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_emhp9ia F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_kqobl40(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_kqobl40 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_m244brh(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_m244brh F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_nmm6h5f(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_nmm6h5f F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_r51vrc8_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_r51vrc8_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)384ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_rtkd3qo(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_rtkd3qo F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_s9eh08e(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_s9eh08e F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_sqitcho(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_sqitcho F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_v0p8ic9 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)12ULL), ((uint64_t)4ULL));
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
    void * t3 = (void *)(((uint8_t *)t2) + 1648);
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)a1));
    gm_f_truncate_7r782uc(t3, t4);
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 1688);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)a1) + 8));
    gm_f_truncate_daelje0(t6, t7);
    void * t8 = gm_l0;
    void * t9 = (void *)(((uint8_t *)t8) + 1768);
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)a1) + 16));
    gm_f_truncate_dsb08pk(t9, t10);
    void * t11 = gm_l0;
    void * t12 = (void *)(((uint8_t *)t11) + 1728);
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
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_show_ref_aqt1t7c F;
    void * gm_l0; /* t */
    void * gm_l1; /* e */
    gm_tmm67r2c94d5j gm_l3; /* p */
    GM_STACK_CHECK(&F, 200u);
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
    void * t7 = gm_l1;
    gm_b0_1 t8 = gm_f_effect_ref_6sjtehp((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) void gm_f_swap_frame_4j63sdr(void *gm_out, void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_swap_frame_4j63sdr F;
    void * gm_l0; /* cx */
    GM_STACK_CHECK_SHALLOW(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        memmove(((uint8_t *)&F.l2), ((uint8_t *)t2), 384);
    }
    {
        void * t3 = gm_l0;
        memmove(((uint8_t *)t3), ((uint8_t *)a1), 384);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 384);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_truncate_36vf02g(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_36vf02g F;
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
inline __attribute__((aligned(4))) void gm_f_truncate_7aasjoi(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_7aasjoi F;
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
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 48)));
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
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 144, 36);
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
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 144, 36);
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
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 144, 36);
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
inline __attribute__((aligned(4))) void gm_f_truncate_itj4ge7(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_itj4ge7 F;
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
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
inline __attribute__((aligned(4))) void gm_f_truncate_k0voaim(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_k0voaim F;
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
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 144, 36);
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
inline __attribute__((aligned(4))) void * gm_f_unit_ohk62mc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_unit_ohk62mc F;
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
    gm_t88rcucg1b7uk t4 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) void * gm_f_cancel_call_ta1t2g9(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_cancel_call_ta1t2g9 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* k */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    GM_STACK_CHECK(&F, 316u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    uint8_t t3 = gm_f_in_ctl_clause_f2fv82c(t2);
    uint8_t t4 = (uint8_t)!t3;
    if (t4) {
        void * t5 = gm_l0;
        gm_tl874t2atnlh3 t6 = gm_l3;
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(gm_sos40igebm3f3));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(67));
        gm_b0_1 t8 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t5, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t9 = gm_l0;
        uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t9) + 148));
        if (t10) {
            void * t11 = gm_l0;
            gm_tl874t2atnlh3 t12 = gm_l3;
            gm_b16_8 t13;
            GM_ST(void *, (uint8_t *)&t13, (void *)(gm_svhrunnoq17se));
            GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(50));
            gm_b0_1 t14 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t11, t12, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t16 = (t15 > ((uint64_t)0ULL));
    if (t16) {
        void * t17 = gm_l0;
        gm_tl874t2atnlh3 t18 = gm_l3;
        gm_b16_8 t19;
        GM_ST(void *, (uint8_t *)&t19, (void *)(gm_sslt859lt3e1p));
        GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(31));
        gm_b0_1 t20 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t17, t18, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t21 = gm_l0;
    void * t22 = GM_LD(void *, (((uint8_t *)t21) + 384));
    void * t23 = (void *)(((uint8_t *)t22) + 8);
    gm_t88rcucg1b7uk t24 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t25 = gm_l1;
    gm_tl874t2atnlh3 t26 = gm_l3;
    gm_tmun1frmr8p8u t27;
    memset(&t27, 0, sizeof t27);
    GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)53ULL));
    GM_ST(void *, ((uint8_t *)&t27 + 8), t25);
    void * t28 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t24, &t27, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t28;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_check_handled_coincidenc_10aiigb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_check_handled_coincidenc_10aiigb F;
    void * gm_l0; /* cx */
    uint64_t gm_l1; /* start */
    gm_b16_8 gm_l2; /* handled */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_tiilmfd16v3fc gm_l8; /* x */
    GM_STACK_CHECK(&F, 729u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 64));
    uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 64) + 8));
    uint64_t t15 = gm_l1;
    uint64_t t16 = (uintptr_t)t15;
    uint64_t t17 = (uintptr_t)t14;
    if (t16 > t17 || t17 > (uintptr_t)t14) gm_trap_slice(t16, t17, t14, gm_srcn0mgmph5u0oo, 257, 14);
    uint64_t t18 = ((uintptr_t)t14) - (uintptr_t)t15;
    gm_b16_8 t19;
    GM_ST(void *, (uint8_t *)&t19, (void *)(((uint8_t *)t13 + (uintptr_t)t15 * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(t18));
    gm_l3 = t19;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l4;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t25 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t23) + (uintptr_t)t25 * 40), 40);
                        uint32_t t26 = GM_LD(uint32_t, ((uint8_t *)&F.l5));
                        uint8_t t27 = ((t26 == ((uint32_t)0ULL)));
                        if (t27) {
                            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint8_t t29 = (t28 > ((uint64_t)0ULL));
                            if (t29) {
                                void * t30 = gm_l0;
                                gm_tl874t2atnlh3 t31 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l5) + 24));
                                void * t32 = gm_l0;
                                void * t33 = GM_LD(void *, (((uint8_t *)t32) + 384));
                                void * t34 = (void *)(((uint8_t *)t33) + 8);
                                void * t35 = (void *)((uint8_t *)&F.l5);
                                gm_b16_8 t36 = gm_f_show_ref_aqt1t7c((void *)NULL, cx, NULL, t34, t35);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t37 = gm_l0;
                                void * t38 = GM_LD(void *, (((uint8_t *)t37) + 384));
                                void * t39 = (void *)(((uint8_t *)t38) + 8);
                                void * t40 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                void * t42 = (void *)(((uint8_t *)t40) + (uintptr_t)((uint64_t)0ULL) * 24);
                                gm_b16_8 t43 = gm_f_show_ref_aqt1t7c((void *)NULL, cx, NULL, t39, t42);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6j6smj7qoctu t44;
                                GM_ST(gm_b16_8, ((uint8_t *)&t44 + 0), t36);
                                GM_ST(gm_b16_8, ((uint8_t *)&t44 + 16), t43);
                                gm_b16_8 t45 = gm_f_format_rd4d2vn((void *)NULL, cx, NULL, &t44);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&t45));
                                gm_b0_1 t47 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t30, t31, t46);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb3;
                            }
                        }
                        gm_b16_8 t48 = gm_l2;
                        gm_l6 = t48;
                        gm_l7 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t49 = gm_l7;
                                uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                uint8_t t51 = (t49 < t50);
                                if (!t51) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t52 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                    uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                    uint64_t t54 = gm_l7;
                                    {
                                        {
                                            memmove(((uint8_t *)&gm_l8), (((uint8_t *)t52) + (uintptr_t)t54 * 24), 24);
                                            void * t55 = gm_l0;
                                            void * t56 = GM_LD(void *, (((uint8_t *)t55) + 384));
                                            void * t57 = (void *)((uint8_t *)&F.l5);
                                            void * t58 = (void *)((uint8_t *)&gm_l8);
                                            uint8_t t59 = gm_f_may_coincide_f6v7r98(t56, t57, t58);
                                            if (t59) {
                                                void * t60 = gm_l0;
                                                gm_tl874t2atnlh3 t61 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l5) + 24));
                                                void * t62 = gm_l0;
                                                void * t63 = GM_LD(void *, (((uint8_t *)t62) + 384));
                                                void * t64 = (void *)(((uint8_t *)t63) + 8);
                                                void * t65 = (void *)((uint8_t *)&F.l5);
                                                gm_b16_8 t66 = gm_f_show_ref_aqt1t7c((void *)NULL, cx, NULL, t64, t65);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t67 = gm_l0;
                                                void * t68 = GM_LD(void *, (((uint8_t *)t67) + 384));
                                                void * t69 = (void *)(((uint8_t *)t68) + 8);
                                                void * t70 = (void *)((uint8_t *)&gm_l8);
                                                gm_b16_8 t71 = gm_f_show_ref_aqt1t7c((void *)NULL, cx, NULL, t69, t70);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_t6j6smj7qoctu t72;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t72 + 0), t66);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t72 + 16), t71);
                                                gm_b16_8 t73 = gm_f_format_sgnhhmi((void *)NULL, cx, NULL, &t72);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t74 = GM_LD(gm_b16_8, ((uint8_t *)&t73));
                                                gm_b0_1 t75 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t60, t61, t74);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb6;
                                            }
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 264, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t76 = gm_l7;
                                uint64_t r77; bool o78 = __builtin_add_overflow(t76, ((uint64_t)1ULL), &r77);
                                uint64_t t79 = r77;
                                gm_l7 = t79;
                            }
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 257, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t80 = gm_l4;
            uint64_t r81; bool o82 = __builtin_add_overflow(t80, ((uint64_t)1ULL), &r81);
            uint64_t t83 = r81;
            gm_l4 = t83;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_one_handler_euhh29f(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_check_one_handler_euhh29f F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* handled */
    gm_tiilmfd16v3fc gm_l2; /* eref */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_tiilmfd16v3fc gm_l6; /* x */
    GM_STACK_CHECK(&F, 314u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    gm_l3 = a3;
    gm_b16_8 t7 = gm_l1;
    gm_l4 = t7;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t8 = gm_l5;
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                void * t11 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t13 = gm_l5;
                {
                    {
                        memmove(((uint8_t *)&gm_l6), (((uint8_t *)t11) + (uintptr_t)t13 * 24), 24);
                        void * t14 = (void *)((uint8_t *)&gm_l6);
                        void * t15 = (void *)((uint8_t *)&gm_l2);
                        int32_t t16 = gm_f_cmp_ref_8ntrqll(t14, t15);
                        uint8_t t17 = ((t16 == ((int32_t)0LL)));
                        if (t17) {
                            void * t18 = gm_l0;
                            gm_tl874t2atnlh3 t19 = gm_l3;
                            void * t20 = gm_l0;
                            void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
                            void * t22 = (void *)(((uint8_t *)t21) + 8);
                            uint32_t t23 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                            gm_b16_8 t24 = gm_f_effect_name_prpp0ip(t22, t23);
                            gm_tnpifv20irnph t25;
                            GM_ST(gm_b16_8, ((uint8_t *)&t25 + 0), t24);
                            gm_b16_8 t26 = gm_f_format_2ommnur((void *)NULL, cx, NULL, t25);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&t26));
                            gm_b0_1 t28 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t18, t19, t27);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 181, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t29 = gm_l5;
            uint64_t r30; bool o31 = __builtin_add_overflow(t29, ((uint64_t)1ULL), &r30);
            uint64_t t32 = r30;
            gm_l5 = t32;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_check_pending_handler_l4msk6j(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tkn42u7na3t81 a2) {
    struct gm_fr_check_pending_handler_l4msk6j F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* hid */
    gm_tkn42u7na3t81 gm_l2; /* with_expect */
    gm_tf5srh4mp4b3i gm_l3; /* found */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    uint64_t gm_l8; /* i */
    uint64_t gm_l12; /* nscopes */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* k */
    void * gm_l19; /* sc */
    uint64_t gm_l20; /* len */
    uint64_t gm_l23; /* nc */
    uint64_t gm_l25; /* nl */
    uint64_t gm_l27; /* nh */
    uint64_t gm_l28; /* performed */
    gm_b16_8 gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint64_t gm_l33; /* <tmp> */
    uint64_t gm_l34; /* k */
    GM_STACK_CHECK(&F, 4145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9gtoko04lpgj gm_l37;
    gm_ta7fvse6v13pf gm_l38;
    gm_ta7fvse6v13pf gm_l39;
    {
        gm_tf5srh4mp4b3i t28;
        memset(&t28, 0, sizeof t28);
        gm_l3 = t28;
        void * t29 = gm_l0;
        gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)t29) + 1160));
        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
        gm_l4 = t31;
        gm_l5 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t32 = gm_l5;
                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint8_t t34 = (t32 < t33);
                if (!t34) {
                    goto gm_lb1;
                }
                {
                    {
                        uint64_t t35 = gm_l5;
                        void * t36 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint64_t t38 = gm_l5;
                        gm_tkhl5gcodu1a6 t39 = GM_LD(gm_tkhl5gcodu1a6, (((uint8_t *)t36) + (uintptr_t)t38 * 80));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l37 + 0), t35);
                        GM_ST(gm_tkhl5gcodu1a6, ((uint8_t *)&gm_l37 + 8), t39);
                    }
                    {
                        {
                            uint64_t t40 = GM_LD(uint64_t, ((uint8_t *)&gm_l37));
                            gm_l6 = t40;
                            memmove(((uint8_t *)&F.l7), (((uint8_t *)&gm_l37) + 8), 80);
                            uint32_t t41 = GM_LD(uint32_t, ((uint8_t *)&F.l7));
                            uint32_t t42 = gm_l1;
                            uint8_t t43 = ((t41 == t42));
                            if (t43) {
                                uint64_t t44 = gm_l6;
                                gm_tf5srh4mp4b3i t45;
                                GM_ST(uint8_t, (uint8_t *)&t45 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t45 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t45 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t45), t44);
                                ((uint8_t *)&t45)[8] = 1;
                                gm_l3 = t45;
                                goto gm_lb1;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 398, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t46 = gm_l5;
                uint64_t r47; bool o48 = __builtin_add_overflow(t46, ((uint64_t)1ULL), &r47);
                uint64_t t49 = r47;
                gm_l5 = t49;
            }
        }
gm_lb1:;
        uint8_t t50 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
        if (t50) {
            uint64_t t51 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
            gm_l8 = t51;
        } else {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t52 = gm_l0;
        void * t53 = (void *)(((uint8_t *)t52) + 1160);
        uint64_t t54 = gm_l8;
        gm_f_remove_5pvnsnk((void *)&F.l9, t53, t54);
        gm_trqfvmjtt4sij t55;
        gm_f_list_g3vmkan_2((void *)&t55, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t55;
        {
            for (;;) {
                void * t56 = gm_l0;
                uint64_t t57 = GM_LD(uint64_t, ((((uint8_t *)t56) + 840) + 8));
                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 32));
                uint8_t t59 = (t57 > t58);
                if (!t59) {
                    goto gm_lb6;
                }
                {
                    {
                        void * t60 = gm_l0;
                        void * t61 = (void *)(((uint8_t *)t60) + 840);
                        gm_f_pop_f3uajlg_2((void *)&gm_l38, t61);
                    }
                    uint8_t t62 = (uint8_t)((((uint8_t *)&gm_l38))[384] != 0);
                    if (t62) {
                        memmove(((uint8_t *)&F.l11), ((uint8_t *)&gm_l38), 384);
                    } else {
                        goto gm_lb6;
                    }
                    {
                        void * t63 = (void *)((uint8_t *)&F.l10);
                        void * t64 = gm_l0;
                        gm_tjhr0bdm69ios t65;
                        gm_f_swap_frame_4j63sdr((void *)&t65, t64, &(*(gm_tjhr0bdm69ios *)((uint8_t *)&F.l11)));
                        gm_b0_1 t66 = gm_f_push_8h1r7s6_2((void *)NULL, cx, NULL, t63, &t65);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                }
gm_lb8:;
            }
        }
gm_lb6:;
    }
    {
        uint64_t t67 = GM_LD(uint64_t, ((((uint8_t *)&F.l9) + 40) + 8));
        gm_l12 = t67;
        gm_trqfvmjtt4sij t68;
        gm_f_list_t7903ef((void *)&t68, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l13 = t68;
        void * t69 = (void *)((uint8_t *)&F.l13);
        void * t70 = gm_l0;
        void * t71 = GM_LD(void *, (((uint8_t *)t70) + 400));
        uint64_t t72 = GM_LD(uint64_t, ((((uint8_t *)t70) + 400) + 8));
        uint64_t t73 = gm_l12;
        uint64_t t74 = (uintptr_t)t73;
        uint64_t t75 = (uintptr_t)t72;
        if (t74 > t75 || t75 > (uintptr_t)t72) gm_trap_slice(t74, t75, t72, gm_srcn0mgmph5u0oo, 414, 26);
        uint64_t t76 = ((uintptr_t)t72) - (uintptr_t)t73;
        gm_b16_8 t77;
        GM_ST(void *, (uint8_t *)&t77, (void *)(((uint8_t *)t71 + (uintptr_t)t73 * 40)));
        GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(t76));
        gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
        gm_b0_1 t79 = gm_f_extend_oe972vj((void *)NULL, cx, NULL, t69, t78);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t80 = gm_l0;
        void * t81 = (void *)(((uint8_t *)t80) + 400);
        uint64_t t82 = gm_l12;
        gm_f_truncate_itj4ge7(t81, t82);
        gm_trqfvmjtt4sij t83;
        gm_f_list_go2qg0b((void *)&t83, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t83;
        void * t84 = (void *)((uint8_t *)&F.l14);
        void * t85 = gm_l0;
        void * t86 = GM_LD(void *, (((uint8_t *)t85) + 880));
        uint64_t t87 = GM_LD(uint64_t, ((((uint8_t *)t85) + 880) + 8));
        uint64_t t88 = gm_l12;
        uint64_t t89 = (uintptr_t)t88;
        uint64_t t90 = (uintptr_t)t87;
        if (t89 > t90 || t90 > (uintptr_t)t87) gm_trap_slice(t89, t90, t87, gm_srcn0mgmph5u0oo, 417, 26);
        uint64_t t91 = ((uintptr_t)t87) - (uintptr_t)t88;
        gm_b16_8 t92;
        GM_ST(void *, (uint8_t *)&t92, (void *)(((uint8_t *)t86 + (uintptr_t)t88 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(t91));
        gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&t92));
        gm_b0_1 t94 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t84, t93);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t95 = gm_l0;
        void * t96 = (void *)(((uint8_t *)t95) + 880);
        uint64_t t97 = gm_l12;
        gm_f_truncate_eoppkeo(t96, t97);
        gm_trqfvmjtt4sij t98;
        gm_f_list_7mlcud7((void *)&t98, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l15 = t98;
        gm_l17 = ((uint64_t)0ULL);
        uint64_t t99 = gm_l12;
        gm_l16 = t99;
        {
            for (;;) {
                uint64_t t100 = gm_l17;
                uint64_t t101 = gm_l16;
                uint8_t t102 = (t100 < t101);
                if (!t102) {
                    goto gm_lb9;
                }
                {
                    {
                        {
                            uint64_t t103 = gm_l17;
                            gm_l18 = t103;
                            void * t104 = gm_l0;
                            void * t105 = GM_LD(void *, (((uint8_t *)t104) + 400));
                            uint64_t t106 = GM_LD(uint64_t, ((((uint8_t *)t104) + 400) + 8));
                            uint64_t t107 = gm_l18;
                            if ((uintptr_t)t107 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t107, t106, gm_srcn0mgmph5u0oo, 421, 16);
                            void * t108 = (void *)(((uint8_t *)t105) + (uintptr_t)t107 * 40);
                            gm_l19 = t108;
                            void * t109 = GM_LD(void *, (((uint8_t *)&F.l9) + 40));
                            uint64_t t110 = GM_LD(uint64_t, ((((uint8_t *)&F.l9) + 40) + 8));
                            uint64_t t111 = gm_l18;
                            uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)t109) + (uintptr_t)t111 * 8));
                            void * t113 = gm_l19;
                            uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)t113) + 8));
                            uint64_t t115 = (t112 < t114 ? t112 : t114);
                            gm_l20 = t115;
                            gm_trqfvmjtt4sij t116;
                            gm_f_list_fs7kvfg((void *)&t116, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l21 = t116;
                            void * t117 = (void *)((uint8_t *)&F.l21);
                            void * t118 = gm_l19;
                            void * t119 = GM_LD(void *, ((uint8_t *)t118));
                            uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)t118) + 8));
                            uint64_t t121 = gm_l20;
                            uint64_t t122 = (uintptr_t)t121;
                            uint64_t t123 = (uintptr_t)t120;
                            if (t122 > t123 || t123 > (uintptr_t)t120) gm_trap_slice(t122, t123, t120, gm_srcn0mgmph5u0oo, 424, 21);
                            uint64_t t124 = ((uintptr_t)t120) - (uintptr_t)t121;
                            gm_b16_8 t125;
                            GM_ST(void *, (uint8_t *)&t125, (void *)(((uint8_t *)t119 + (uintptr_t)t121 * 128)));
                            GM_ST(uintptr_t, (uint8_t *)&t125 + 8, (uintptr_t)(t124));
                            gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
                            gm_b0_1 t127 = gm_f_extend_5b5kjjl((void *)NULL, cx, NULL, t117, t126);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t128 = (void *)((uint8_t *)&F.l15);
                            gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                            gm_b0_1 t130 = gm_f_push_f4l3f1p((void *)NULL, cx, NULL, t128, t129);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t131 = gm_l19;
                            uint64_t t132 = gm_l20;
                            gm_f_truncate_36vf02g(t131, t132);
                            goto gm_lb12;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 420, 5);
                    }
gm_lb12:;
                }
gm_lb11:;
                uint64_t t133 = gm_l17;
                uint64_t r134; bool o135 = __builtin_add_overflow(t133, ((uint64_t)1ULL), &r134);
                uint64_t t136 = r134;
                gm_l17 = t136;
            }
        }
gm_lb9:;
    }
    {
        gm_trqfvmjtt4sij t137;
        gm_f_list_1jabh22((void *)&t137, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l22 = t137;
        uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 56));
        void * t139 = gm_l0;
        void * t140 = GM_LD(void *, (((uint8_t *)t139) + 384));
        uint64_t t141 = GM_LD(uint64_t, ((((uint8_t *)t140) + 1728) + 8));
        uint64_t t142 = (t138 < t141 ? t138 : t141);
        gm_l23 = t142;
        void * t143 = (void *)((uint8_t *)&F.l22);
        void * t144 = gm_l0;
        void * t145 = GM_LD(void *, (((uint8_t *)t144) + 384));
        void * t146 = GM_LD(void *, (((uint8_t *)t145) + 1728));
        uint64_t t147 = GM_LD(uint64_t, ((((uint8_t *)t145) + 1728) + 8));
        uint64_t t148 = gm_l23;
        uint64_t t149 = (uintptr_t)t148;
        uint64_t t150 = (uintptr_t)t147;
        if (t149 > t150 || t150 > (uintptr_t)t147) gm_trap_slice(t149, t150, t147, gm_srcn0mgmph5u0oo, 430, 26);
        uint64_t t151 = ((uintptr_t)t147) - (uintptr_t)t148;
        gm_b16_8 t152;
        GM_ST(void *, (uint8_t *)&t152, (void *)(((uint8_t *)t146 + (uintptr_t)t148 * 128)));
        GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(t151));
        gm_b16_8 t153 = GM_LD(gm_b16_8, ((uint8_t *)&t152));
        gm_b0_1 t154 = gm_f_extend_ehh2367((void *)NULL, cx, NULL, t143, t153);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t155 = gm_l0;
        void * t156 = GM_LD(void *, (((uint8_t *)t155) + 384));
        void * t157 = (void *)(((uint8_t *)t156) + 1728);
        uint64_t t158 = gm_l23;
        gm_f_truncate_upeumbt(t157, t158);
        gm_trqfvmjtt4sij t159;
        gm_f_list_lgereu6((void *)&t159, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l24 = t159;
        uint64_t t160 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 64));
        void * t161 = gm_l0;
        uint64_t t162 = GM_LD(uint64_t, ((((uint8_t *)t161) + 104) + 8));
        uint64_t t163 = (t160 < t162 ? t160 : t162);
        gm_l25 = t163;
        void * t164 = (void *)((uint8_t *)&F.l24);
        void * t165 = gm_l0;
        void * t166 = GM_LD(void *, (((uint8_t *)t165) + 104));
        uint64_t t167 = GM_LD(uint64_t, ((((uint8_t *)t165) + 104) + 8));
        uint64_t t168 = gm_l25;
        uint64_t t169 = (uintptr_t)t168;
        uint64_t t170 = (uintptr_t)t167;
        if (t169 > t170 || t170 > (uintptr_t)t167) gm_trap_slice(t169, t170, t167, gm_srcn0mgmph5u0oo, 434, 26);
        uint64_t t171 = ((uintptr_t)t167) - (uintptr_t)t168;
        gm_b16_8 t172;
        GM_ST(void *, (uint8_t *)&t172, (void *)(((uint8_t *)t166 + (uintptr_t)t168 * 48)));
        GM_ST(uintptr_t, (uint8_t *)&t172 + 8, (uintptr_t)(t171));
        gm_b16_8 t173 = GM_LD(gm_b16_8, ((uint8_t *)&t172));
        gm_b0_1 t174 = gm_f_extend_717snqd((void *)NULL, cx, NULL, t164, t173);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t175 = gm_l0;
        void * t176 = (void *)(((uint8_t *)t175) + 104);
        uint64_t t177 = gm_l25;
        gm_f_truncate_7aasjoi(t176, t177);
        gm_trqfvmjtt4sij t178;
        gm_f_list_084fcd6((void *)&t178, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l26 = t178;
        uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 72));
        void * t180 = gm_l0;
        uint64_t t181 = GM_LD(uint64_t, ((((uint8_t *)t180) + 304) + 8));
        uint64_t t182 = (t179 < t181 ? t179 : t181);
        gm_l27 = t182;
        void * t183 = (void *)((uint8_t *)&F.l26);
        void * t184 = gm_l0;
        void * t185 = GM_LD(void *, (((uint8_t *)t184) + 304));
        uint64_t t186 = GM_LD(uint64_t, ((((uint8_t *)t184) + 304) + 8));
        uint64_t t187 = gm_l27;
        uint64_t t188 = (uintptr_t)t187;
        uint64_t t189 = (uintptr_t)t186;
        if (t188 > t189 || t189 > (uintptr_t)t186) gm_trap_slice(t188, t189, t186, gm_srcn0mgmph5u0oo, 438, 27);
        uint64_t t190 = ((uintptr_t)t186) - (uintptr_t)t187;
        gm_b16_8 t191;
        GM_ST(void *, (uint8_t *)&t191, (void *)(((uint8_t *)t185 + (uintptr_t)t187 * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t191 + 8, (uintptr_t)(t190));
        gm_b16_8 t192 = GM_LD(gm_b16_8, ((uint8_t *)&t191));
        gm_b0_1 t193 = gm_f_extend_74ac4hb((void *)NULL, cx, NULL, t183, t192);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t194 = gm_l0;
        void * t195 = (void *)(((uint8_t *)t194) + 304);
        uint64_t t196 = gm_l27;
        gm_f_truncate_k0voaim(t195, t196);
        void * t197 = gm_l0;
        uint64_t t198 = GM_LD(uint64_t, ((((uint8_t *)t197) + 64) + 8));
        gm_l28 = t198;
    }
    {
        void * t199 = gm_l0;
        uint32_t t200 = gm_l1;
        void * t201 = GM_LD(void *, (((uint8_t *)&F.l9) + 8));
        gm_tkn42u7na3t81 t202 = gm_l2;
        gm_tl874t2atnlh3 t203 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l9) + 16));
        gm_b0_1 t204 = gm_f_handler_clauses_mvttmfg((void *)NULL, cx, NULL, t199, t200, t201, t202, t203);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t205 = gm_l0;
        void * t206 = GM_LD(void *, (((uint8_t *)t205) + 64));
        uint64_t t207 = GM_LD(uint64_t, ((((uint8_t *)t205) + 64) + 8));
        uint64_t t208 = gm_l28;
        uint64_t t209 = (uintptr_t)t208;
        uint64_t t210 = (uintptr_t)t207;
        if (t209 > t210 || t210 > (uintptr_t)t207) gm_trap_slice(t209, t210, t207, gm_srcn0mgmph5u0oo, 442, 14);
        uint64_t t211 = ((uintptr_t)t207) - (uintptr_t)t208;
        gm_b16_8 t212;
        GM_ST(void *, (uint8_t *)&t212, (void *)(((uint8_t *)t206 + (uintptr_t)t208 * 40)));
        GM_ST(uintptr_t, (uint8_t *)&t212 + 8, (uintptr_t)(t211));
        gm_l29 = t212;
        gm_l30 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t213 = gm_l30;
                uint64_t t214 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                uint8_t t215 = (t213 < t214);
                if (!t215) {
                    goto gm_lb14;
                }
                {
                    void * t216 = GM_LD(void *, ((uint8_t *)&gm_l29));
                    uint64_t t217 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                    uint64_t t218 = gm_l30;
                    {
                        {
                            memmove(((uint8_t *)&F.l31), (((uint8_t *)t216) + (uintptr_t)t218 * 40), 40);
                            void * t219 = gm_l0;
                            gm_tl874t2atnlh3 t220 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l31) + 24));
                            uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 72));
                            gm_b0_1 t222 = gm_f_shield_2k6eclc((void *)NULL, cx, NULL, t219, t220, t221);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb17;
                        }
gm_lb18:;
                        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 442, 5);
                    }
gm_lb17:;
                }
gm_lb16:;
                uint64_t t223 = gm_l30;
                uint64_t r224; bool o225 = __builtin_add_overflow(t223, ((uint64_t)1ULL), &r224);
                uint64_t t226 = r224;
                gm_l30 = t226;
            }
        }
gm_lb14:;
        void * t227 = gm_l0;
        void * t228 = (void *)(((uint8_t *)t227) + 304);
        gm_b16_8 t229 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
        gm_b16_8 t230 = GM_LD(gm_b16_8, ((uint8_t *)&t229));
        gm_b0_1 t231 = gm_f_extend_74ac4hb((void *)NULL, cx, NULL, t228, t230);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t232 = gm_l0;
        void * t233 = (void *)(((uint8_t *)t232) + 104);
        gm_b16_8 t234 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
        gm_b16_8 t235 = GM_LD(gm_b16_8, ((uint8_t *)&t234));
        gm_b0_1 t236 = gm_f_extend_717snqd((void *)NULL, cx, NULL, t233, t235);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t237 = gm_l0;
        void * t238 = GM_LD(void *, (((uint8_t *)t237) + 384));
        void * t239 = (void *)(((uint8_t *)t238) + 1728);
        gm_b16_8 t240 = GM_LD(gm_b16_8, ((uint8_t *)&F.l22));
        gm_b16_8 t241 = GM_LD(gm_b16_8, ((uint8_t *)&t240));
        gm_b0_1 t242 = gm_f_extend_ehh2367((void *)NULL, cx, NULL, t239, t241);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l33 = ((uint64_t)0ULL);
        uint64_t t243 = gm_l12;
        gm_l32 = t243;
        {
            for (;;) {
                uint64_t t244 = gm_l33;
                uint64_t t245 = gm_l32;
                uint8_t t246 = (t244 < t245);
                if (!t246) {
                    goto gm_lb19;
                }
                {
                    {
                        {
                            uint64_t t247 = gm_l33;
                            gm_l34 = t247;
                            void * t248 = gm_l0;
                            void * t249 = GM_LD(void *, (((uint8_t *)t248) + 400));
                            uint64_t t250 = GM_LD(uint64_t, ((((uint8_t *)t248) + 400) + 8));
                            uint64_t t251 = gm_l34;
                            if ((uintptr_t)t251 >= (uintptr_t)(t250)) gm_trap_index((uintptr_t)t251, t250, gm_srcn0mgmph5u0oo, 446, 27);
                            void * t252 = (void *)(((uint8_t *)t249) + (uintptr_t)t251 * 40);
                            void * t253 = GM_LD(void *, ((uint8_t *)&F.l15));
                            uint64_t t254 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                            uint64_t t255 = gm_l34;
                            if ((uintptr_t)t255 >= (uintptr_t)(t254)) gm_trap_index((uintptr_t)t255, t254, gm_srcn0mgmph5u0oo, 446, 47);
                            gm_b16_8 t256 = GM_LD(gm_b16_8, (((uint8_t *)t253) + (uintptr_t)t255 * 16));
                            gm_b16_8 t257 = GM_LD(gm_b16_8, ((uint8_t *)&t256));
                            gm_b0_1 t258 = gm_f_extend_5b5kjjl((void *)NULL, cx, NULL, t252, t257);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb22;
                        }
gm_lb23:;
                        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 446, 5);
                    }
gm_lb22:;
                }
gm_lb21:;
                uint64_t t259 = gm_l33;
                uint64_t r260; bool o261 = __builtin_add_overflow(t259, ((uint64_t)1ULL), &r260);
                uint64_t t262 = r260;
                gm_l33 = t262;
            }
        }
gm_lb19:;
    }
    {
        void * t263 = gm_l0;
        void * t264 = (void *)(((uint8_t *)t263) + 400);
        gm_b16_8 t265 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
        gm_b16_8 t266 = GM_LD(gm_b16_8, ((uint8_t *)&t265));
        gm_b0_1 t267 = gm_f_extend_oe972vj((void *)NULL, cx, NULL, t264, t266);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t268 = gm_l0;
        void * t269 = (void *)(((uint8_t *)t268) + 880);
        gm_b16_8 t270 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
        gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&t270));
        gm_b0_1 t272 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t269, t271);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            for (;;) {
                {
                    void * t273 = (void *)((uint8_t *)&F.l10);
                    gm_f_pop_f3uajlg_2((void *)&gm_l39, t273);
                }
                uint8_t t274 = (uint8_t)((((uint8_t *)&gm_l39))[384] != 0);
                if (!t274) {
                    goto gm_lb24;
                }
                {
                    memmove(((uint8_t *)&F.l35), ((uint8_t *)&gm_l39), 384);
                }
                {
                    {
                        void * t275 = gm_l0;
                        gm_tjhr0bdm69ios t276 = GM_LD(gm_tjhr0bdm69ios, ((uint8_t *)&F.l35));
                        gm_f_swap_frame_4j63sdr((void *)&F.l36, t275, &t276);
                    }
                    {
                        void * t277 = gm_l0;
                        void * t278 = (void *)(((uint8_t *)t277) + 840);
                        gm_b0_1 t279 = gm_f_push_8h1r7s6_2((void *)NULL, cx, NULL, t278, &(*(gm_tjhr0bdm69ios *)((uint8_t *)&F.l36)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                }
gm_lb26:;
            }
        }
gm_lb24:;
        F.ret = GM_ZERO(gm_b0_1);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_pending_handlers_o_sunakri(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_check_pending_handlers_o_sunakri F;
    void * gm_l0; /* cx */
    uint64_t gm_l1; /* depth */
    uint64_t gm_l2; /* scopes */
    gm_t9805qtonbsag gm_l3; /* hid */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint32_t gm_l7; /* h */
    GM_STACK_CHECK(&F, 252u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t12) + 840) + 8));
    gm_l1 = t13;
    void * t14 = gm_l0;
    uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t14) + 400) + 8));
    gm_l2 = t15;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                gm_t9805qtonbsag t16;
                memset(&t16, 0, sizeof t16);
                gm_l3 = t16;
                void * t17 = gm_l0;
                gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)t17) + 1160));
                gm_l4 = t18;
                gm_l5 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t19 = gm_l5;
                        uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint8_t t21 = (t19 < t20);
                        if (!t21) {
                            goto gm_lb4;
                        }
                        {
                            void * t22 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t24 = gm_l5;
                            {
                                {
                                    memmove(((uint8_t *)&F.l6), (((uint8_t *)t22) + (uintptr_t)t24 * 80), 80);
                                    {
                                        {
                                            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 32));
                                            uint64_t t26 = gm_l1;
                                            uint8_t t27 = ((t25 == t26));
                                            if (!t27) {
                                                goto gm_lb10;
                                            }
                                            uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)&F.l6) + 40) + 8));
                                            uint64_t t29 = gm_l2;
                                            uint8_t t30 = (t28 >= t29);
                                            if (!t30) {
                                                goto gm_lb10;
                                            }
                                            uint32_t t31 = GM_LD(uint32_t, ((uint8_t *)&F.l6));
                                            gm_t9805qtonbsag t32;
                                            GM_ST(uint8_t, (uint8_t *)&t32 + 5, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t32 + 6, 0);
                                            GM_ST(uint32_t, ((uint8_t *)&t32), t31);
                                            ((uint8_t *)&t32)[4] = 1;
                                            gm_l3 = t32;
                                            goto gm_lb4;
                                        }
gm_lb10:;
                                    }
gm_lb9:;
                                    goto gm_lb7;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 473, 9);
                            }
gm_lb7:;
                        }
gm_lb6:;
                        uint64_t t33 = gm_l5;
                        uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
                        uint64_t t36 = r34;
                        gm_l5 = t36;
                    }
                }
gm_lb4:;
                uint8_t t37 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
                if (t37) {
                    uint32_t t38 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                    gm_l7 = t38;
                } else {
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
                void * t39 = gm_l0;
                uint32_t t40 = gm_l7;
                gm_tkn42u7na3t81 t41;
                memset(&t41, 0, sizeof t41);
                gm_b0_1 t42 = gm_f_check_pending_handler_l4msk6j((void *)NULL, cx, NULL, t39, t40, t41);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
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
inline __attribute__((aligned(4))) void * gm_f_clause_body_93ierdg(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_clause_body_93ierdg F;
    void * gm_l0; /* cx */
    void * gm_l1; /* body */
    gm_t9qkh0rsooc8d gm_l2; /* kind */
    gm_t88rcucg1b7uk gm_l3; /* ret */
    GM_STACK_CHECK(&F, 317u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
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
        if (t9) {
            void * t11 = gm_l1;
            F.ret = t11;
            goto gm_fret;
        }
    }
    gm_t9qkh0rsooc8d t12 = gm_l2;
    uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&t12) + 0));
    uint8_t t14 = (uint8_t)((t13 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t15;
    GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)2ULL));
    if (t14) {
        void * t16 = gm_l0;
        void * t17 = GM_LD(void *, (((uint8_t *)t16) + 384));
        void * t18 = (void *)(((uint8_t *)t17) + 8);
        void * t19 = gm_l1;
        gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t19));
        uint8_t t21 = gm_f_is_error_8k27gd1(t18, GM_CONV(gm_csguankko4lmhd, t20));
        uint8_t t22 = (uint8_t)!t21;
        if (t22) {
            void * t23 = gm_l0;
            void * t24 = gm_l1;
            gm_tl874t2atnlh3 t25 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t24) + 72));
            gm_b16_8 t26;
            GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sfljf7mvjr19m));
            GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(105));
            gm_b0_1 t27 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t23, t25, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t28 = gm_l1;
        F.ret = t28;
        goto gm_fret;
    }
    void * t29 = gm_l0;
    void * t30 = gm_l1;
    gm_t88rcucg1b7uk t31 = gm_l3;
    void * t32 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t29, t30, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t32;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint32_t gm_f_clause_fn_qrr198q(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_t88rcucg1b7uk a3, const void * a4) {
    struct gm_fr_clause_fn_qrr198q F;
    void * gm_l0; /* cx */
    void * gm_l1; /* c */
    gm_b16_8 gm_l2; /* params */
    gm_t88rcucg1b7uk gm_l3; /* ret */
    uint32_t gm_l5; /* fn_id */
    gm_b16_8 gm_l6; /* ids */
    void * gm_l7; /* body */
    GM_STACK_CHECK(&F, 915u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l1;
    uint64_t t3 = GM_LD(uint64_t, ((((uint8_t *)t2) + 32) + 8));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t5 = (!(t3 == t4));
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l1;
        gm_tl874t2atnlh3 t8 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t7) + 56));
        void * t9 = gm_l1;
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)t9));
        uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        gm_t3877pk7lv748 t12;
        GM_ST(gm_b16_8, ((uint8_t *)&t12 + 0), t10);
        GM_ST(uint64_t, ((uint8_t *)&t12 + 16), t11);
        gm_b16_8 t13 = gm_f_format_2leeume((void *)NULL, cx, NULL, &t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&t13));
        gm_b0_1 t15 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t6, t8, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, (((uint8_t *)t16) + 384));
    void * t18 = gm_l1;
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)t18));
    void * t20 = gm_l1;
    gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t20) + 56));
    void * t22 = gm_l0;
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 392));
    gm_b16_8 t24 = gm_l2;
    gm_t88rcucg1b7uk t25 = gm_l3;
    gm_t9qkh0rsooc8d t26;
    GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)2ULL));
    gm_tnpifv20irnph t27 = gm_f_empty_effects_r0iv3pv();
    uint32_t t28 = gm_f_new_nested_fn_r5u4ioo((void *)NULL, cx, NULL, t17, t26, t19, t21, t23, t24, t25, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t28;
    void * t29 = gm_l0;
    uint32_t t30 = gm_l5;
    gm_t88rcucg1b7uk t31 = gm_l3;
    gm_tnpifv20irnph t32 = gm_f_empty_effects_r0iv3pv();
    gm_b0_1 t33 = gm_f_enter_fn_vo5kel1((void *)NULL, cx, NULL, t29, t30, t31, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t34 = gm_l0;
        gm_tnqmlaad6uchl t35 = GM_LD(gm_tnqmlaad6uchl, ((uint8_t *)a4));
        gm_t403eokj7ifg9 t36;
        GM_ST(uint8_t, (uint8_t *)&t36 + 113, 0);
        GM_ST(uint16_t, (uint8_t *)&t36 + 114, 0);
        GM_ST(uint32_t, (uint8_t *)&t36 + 116, 0);
        GM_ST(gm_tnqmlaad6uchl, ((uint8_t *)&t36), t35);
        ((uint8_t *)&t36)[112] = 1;
        GM_ST(gm_t403eokj7ifg9, (((uint8_t *)t34) + 184), t36);
    }
    void * t37 = gm_l0;
    void * t38 = gm_l1;
    gm_b16_8 t39 = gm_l2;
    gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
    gm_b16_8 t41 = gm_f_declare_clause_params_7bqbscg((void *)NULL, cx, NULL, t37, t38, t40);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t41;
    void * t42 = gm_l0;
    void * t43 = gm_l1;
    gm_t9qkh0rsooc8d t44 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)a4));
    gm_t88rcucg1b7uk t45 = gm_l3;
    void * t46 = gm_f_clause_value_tpeb80m((void *)NULL, cx, NULL, t42, t43, t44, t45);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t46;
    {
        void * t47 = gm_l0;
        gm_f_exit_fn_kj6vbu8((void *)&F.l8, t47);
    }
    void * t48 = gm_l0;
    void * t49 = (void *)(((uint8_t *)t48) + 64);
    gm_b16_8 t50 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 16));
    gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&t50));
    gm_b0_1 t52 = gm_f_extend_43vto3v((void *)NULL, cx, NULL, t49, t51);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t53 = gm_l0;
    void * t54 = GM_LD(void *, (((uint8_t *)t53) + 384));
    void * t55 = GM_LD(void *, (((uint8_t *)t54) + 384));
    uint64_t t56 = GM_LD(uint64_t, ((((uint8_t *)t54) + 384) + 8));
    uint32_t t57 = gm_l5;
    if ((uintptr_t)t57 >= (uintptr_t)(t56)) gm_trap_index((uintptr_t)t57, t56, gm_srcn0mgmph5u0oo, 504, 5);
    void * t58 = gm_l0;
    gm_t9805qtonbsag t59 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t58) + 160));
    GM_ST(gm_t9805qtonbsag, ((((uint8_t *)t55) + (uintptr_t)t57 * 64) + 48), t59);
    {
        void * t60 = gm_l0;
        void * t61 = (void *)(((uint8_t *)t60) + 960);
        uint32_t t62 = gm_l5;
        gm_b16_8 t63 = gm_l6;
        gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
        void * t65 = gm_l7;
        gm_tl93vjpcesj48 t66;
        GM_ST(uint32_t, (uint8_t *)&t66 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t66 + 0), t62);
        GM_ST(gm_b16_8, ((uint8_t *)&t66 + 8), t63);
        GM_ST(gm_b16_8, ((uint8_t *)&t66 + 24), t64);
        GM_ST(void *, ((uint8_t *)&t66 + 40), t65);
        gm_b0_1 t67 = gm_f_push_jd7smj6((void *)NULL, cx, NULL, t61, &t66);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t68 = gm_l5;
    F.ret = t68;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_clause_signature_9v4rkv8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_clause_signature_9v4rkv8 F;
    void * gm_l0; /* s */
    void * gm_l1; /* eref */
    void * gm_l2; /* o */
    gm_b16_8 gm_l3; /* m */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_t88rcucg1b7uk gm_l8; /* ret */
    gm_tl874t2atnlh3 gm_l10; /* span */
    GM_STACK_CHECK(&F, 995u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tj8m6gmlgjilo gm_l11;
    gm_tj8m6gmlgjilo gm_l12;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, (((uint8_t *)t9) + 1048));
    uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 1048) + 8));
    void * t12 = gm_l1;
    uint32_t t13 = GM_LD(uint32_t, ((uint8_t *)t12));
    if ((uintptr_t)t13 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t13, t11, gm_srcn0mgmph5u0oo, 571, 21);
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((((uint8_t *)t10) + (uintptr_t)t13 * 56) + 24));
    gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
    void * t16 = gm_l1;
    gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)t16) + 8));
    gm_b16_8 t18 = gm_f_effect_map_b2f0sd4((void *)NULL, cx, NULL, t15, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t18;
    {
        gm_trqfvmjtt4sij t19;
        gm_f_list_af74s0q((void *)&t19, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t19;
    }
    void * t20 = gm_l2;
    gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)t20) + 24));
    gm_l5 = t21;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t22 = gm_l6;
            uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t24 = (t22 < t23);
            if (!t24) {
                goto gm_lb1;
            }
            {
                void * t25 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t27 = gm_l6;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l7), (((uint8_t *)t25) + (uintptr_t)t27 * 56), 56);
                        }
                        {
                            void * t28 = (void *)((uint8_t *)&F.l4);
                            gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                            void * t30 = gm_l0;
                            gm_t88rcucg1b7uk t31 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l7) + 16));
                            gm_b16_8 t32 = gm_l3;
                            gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
                            gm_t88rcucg1b7uk t34 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t30, t31, t33);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tl874t2atnlh3 t35 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l7) + 20));
                            gm_t9805qtonbsag t36;
                            memset(&t36, 0, sizeof t36);
                            gm_t5v0c8ia6a5mo t37;
                            GM_ST(uint8_t, (uint8_t *)&t37 + 49, 0);
                            GM_ST(uint16_t, (uint8_t *)&t37 + 50, 0);
                            GM_ST(uint32_t, (uint8_t *)&t37 + 52, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t37 + 0), t29);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t37 + 16), t34);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t37 + 20), t35);
                            GM_ST(void *, ((uint8_t *)&t37 + 32), ((void *)0));
                            GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t37 + 40), t36);
                            GM_ST(uint8_t, ((uint8_t *)&t37 + 48), ((uint8_t)0));
                            gm_b0_1 t38 = gm_f_push_o8u01sh((void *)NULL, cx, NULL, t28, &t37);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 573, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t39 = gm_l6;
            uint64_t r40; bool o41 = __builtin_add_overflow(t39, ((uint64_t)1ULL), &r40);
            uint64_t t42 = r40;
            gm_l6 = t42;
        }
    }
gm_lb1:;
    void * t43 = gm_l0;
    void * t44 = gm_l2;
    gm_t88rcucg1b7uk t45 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t44) + 40));
    gm_b16_8 t46 = gm_l3;
    gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&t46));
    gm_t88rcucg1b7uk t48 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t43, t45, t47);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t48;
    void * t49 = gm_l2;
    gm_t9qkh0rsooc8d t50 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t49) + 16));
    uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&t50) + 0));
    uint8_t t52 = (uint8_t)(!(t51 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t53;
    GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)2ULL));
    if (t52) {
        gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_t88rcucg1b7uk t55 = gm_l8;
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tep2drsl9408b *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tep2drsl9408b *)gm_out) + 0), t54);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&(*(gm_tep2drsl9408b *)gm_out) + 16), t55);
        goto gm_fdone;
    }
    {
        {
            void * t56 = GM_LD(void *, ((uint8_t *)&F.l4));
            uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
            uint64_t r58; bool o59 = __builtin_sub_overflow(t57, ((uint64_t)1ULL), &r58);
            uint64_t t60 = r58;
            uint8_t t61 = (t60 < t57);
            if (t61) {
                gm_t5v0c8ia6a5mo t62 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t56) + (uintptr_t)t60 * 56));
                GM_ST(uint8_t, (uint8_t *)&gm_l11 + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l11 + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l11 + 60, 0);
                GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l11), t62);
                ((uint8_t *)&gm_l11)[56] = 1;
            } else {
                memset(&gm_l11, 0, sizeof gm_l11);
            }
            {
                memmove(((uint8_t *)&gm_l12), ((uint8_t *)&gm_l11), 64);
            }
            uint8_t t63 = (uint8_t)((((uint8_t *)&gm_l12))[56] != 0);
            if (!t63) {
                goto gm_lb7;
            }
            {
                memmove(((uint8_t *)&F.l9), ((uint8_t *)&gm_l12), 56);
            }
            gm_tl874t2atnlh3 t64 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l9) + 20));
            gm_l10 = t64;
            goto gm_lb6;
        }
gm_lb7:;
        gm_tl874t2atnlh3 t65 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
        gm_l10 = t65;
    }
gm_lb6:;
    {
        void * t66 = (void *)((uint8_t *)&F.l4);
        gm_b16_8 t67;
        GM_ST(void *, (uint8_t *)&t67, (void *)(gm_s0jbakoflqfkm));
        GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(1));
        void * t68 = gm_l0;
        void * t69 = (void *)(((uint8_t *)t68) + 8);
        gm_t88rcucg1b7uk t70 = gm_l8;
        gm_t53at80pfdus3 t71;
        memset(&t71, 0, sizeof t71);
        GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)18ULL));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t71 + 8), t70);
        gm_t88rcucg1b7uk t72 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t69, &t71);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t73 = gm_l10;
        gm_t9805qtonbsag t74;
        memset(&t74, 0, sizeof t74);
        gm_t5v0c8ia6a5mo t75;
        GM_ST(uint8_t, (uint8_t *)&t75 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&t75 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&t75 + 52, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t75 + 0), t67);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t75 + 16), t72);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t75 + 20), t73);
        GM_ST(void *, ((uint8_t *)&t75 + 32), ((void *)0));
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t75 + 40), t74);
        GM_ST(uint8_t, ((uint8_t *)&t75 + 48), ((uint8_t)0));
        gm_b0_1 t76 = gm_f_push_o8u01sh((void *)NULL, cx, NULL, t66, &t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        void * t78 = gm_l0;
        void * t79 = (void *)(((uint8_t *)t78) + 8);
        gm_t88rcucg1b7uk t80 = gm_f_never_ty_b949mgo((void *)NULL, cx, NULL, t79);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tep2drsl9408b *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tep2drsl9408b *)gm_out) + 0), t77);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&(*(gm_tep2drsl9408b *)gm_out) + 16), t80);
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
inline __attribute__((aligned(4))) void * gm_f_clause_value_tpeb80m(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_clause_value_tpeb80m F;
    void * gm_l0; /* cx */
    void * gm_l1; /* c */
    gm_t9qkh0rsooc8d gm_l2; /* kind */
    gm_t88rcucg1b7uk gm_l3; /* ret */
    gm_tkn42u7na3t81 gm_l4; /* expect */
    void * gm_l6; /* body */
    GM_STACK_CHECK(&F, 220u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t9qkh0rsooc8d t5 = gm_l2;
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&t5) + 0));
    uint8_t t7 = (uint8_t)((t6 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t8;
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)2ULL));
    if (t7) {
        gm_tkn42u7na3t81 t9;
        memset(&t9, 0, sizeof t9);
        gm_l4 = t9;
    } else {
        gm_t88rcucg1b7uk t10 = gm_l3;
        gm_tkn42u7na3t81 t11;
        GM_ST(uint8_t, (uint8_t *)&t11 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t11 + 6, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t11), t10);
        ((uint8_t *)&t11)[4] = 1;
        gm_l4 = t11;
    }
    void * t12 = gm_l1;
    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 48));
    {
        {
            uint8_t t14 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)43ULL));
            if (!t15) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l5), ((((uint8_t *)t13) + 8) + 8), 40);
            void * t16 = gm_l0;
            void * t17 = (void *)((uint8_t *)&F.l5);
            gm_tkn42u7na3t81 t18 = gm_l4;
            void * t19 = gm_f_block_expected_bv4ukm2((void *)NULL, cx, NULL, t16, t17, ((uint8_t)1), t18);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t19;
            goto gm_lb1;
        }
gm_lb2:;
        {
            void * t20 = gm_l0;
            void * t21 = gm_l1;
            void * t22 = GM_LD(void *, (((uint8_t *)t21) + 48));
            gm_tkn42u7na3t81 t23 = gm_l4;
            void * t24 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t20, t22, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t24;
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 559, 13);
    }
gm_lb1:;
    void * t25 = gm_l0;
    void * t26 = gm_l6;
    gm_t9qkh0rsooc8d t27 = gm_l2;
    gm_t88rcucg1b7uk t28 = gm_l3;
    void * t29 = gm_f_clause_body_93ierdg((void *)NULL, cx, NULL, t25, t26, t27, t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t29;
    void * t30 = gm_l0;
    void * t31 = gm_l6;
    void * t32 = gm_f_declare_temps_a7fc14v((void *)NULL, cx, NULL, t30, ((uint64_t)0ULL), t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t32;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_cont_operand_i35ab8d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_cont_operand_i35ab8d F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* what */
    void * gm_l2; /* k */
    void * gm_l3; /* v */
    gm_t88rcucg1b7uk gm_l4; /* t */
    gm_t88rcucg1b7uk gm_l5; /* r */
    GM_STACK_CHECK(&F, 579u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tuqc9k0g5qf5e gm_l6;
    gm_t53at80pfdus3 gm_l7;
    void * t6 = gm_l0;
    uint8_t t7 = gm_f_in_ctl_clause_f2fv82c(t6);
    uint8_t t8 = (uint8_t)!t7;
    if (t8) {
        void * t9 = gm_l0;
        void * t10 = gm_l2;
        gm_tl874t2atnlh3 t11 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t10) + 80));
        gm_b16_8 t12 = gm_l1;
        gm_tnpifv20irnph t13;
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t12);
        gm_b16_8 t14 = gm_f_format_i0hivvb((void *)NULL, cx, NULL, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
        gm_b0_1 t16 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t9, t11, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t17 = gm_l0;
        uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)t17) + 148));
        if (t18) {
            void * t19 = gm_l0;
            void * t20 = gm_l2;
            gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t20) + 80));
            gm_b16_8 t22 = gm_l1;
            gm_tnpifv20irnph t23;
            GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t22);
            gm_b16_8 t24 = gm_f_format_jtr5odb((void *)NULL, cx, NULL, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
            gm_b0_1 t26 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t19, t21, t25);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    void * t27 = gm_l0;
    void * t28 = gm_l2;
    gm_tkn42u7na3t81 t29;
    memset(&t29, 0, sizeof t29);
    void * t30 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t27, t28, t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t30;
    void * t31 = gm_l0;
    void * t32 = (void *)(((uint8_t *)t31) + 440);
    void * t33 = gm_l0;
    void * t34 = GM_LD(void *, (((uint8_t *)t33) + 384));
    void * t35 = gm_l3;
    gm_t88rcucg1b7uk t36 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t35));
    gm_t88rcucg1b7uk t37 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t32, t34, t36);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t37;
    {
        void * t38 = gm_l0;
        void * t39 = GM_LD(void *, (((uint8_t *)t38) + 384));
        void * t40 = (void *)(((uint8_t *)t39) + 8);
        gm_t88rcucg1b7uk t41 = gm_l4;
        gm_f_kind_jcnt4hm((void *)&gm_l7, t40, GM_CONV(gm_csguankko4lmhd, t41));
    }
    {
        {
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)18ULL));
            if (!t43) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t44 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
            gm_l5 = t44;
            void * t45 = gm_l3;
            gm_t88rcucg1b7uk t46 = gm_l5;
            gm_tcpfb8f2ne9p9 t47;
            GM_ST(uint32_t, (uint8_t *)&t47 + 12, 0);
            GM_ST(void *, ((uint8_t *)&t47 + 0), t45);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t47 + 8), t46);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tuqc9k0g5qf5e *)gm_out) + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tuqc9k0g5qf5e *)gm_out) + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tuqc9k0g5qf5e *)gm_out) + 20, 0);
            GM_ST(gm_tcpfb8f2ne9p9, ((uint8_t *)&(*(gm_tuqc9k0g5qf5e *)gm_out)), t47);
            ((uint8_t *)&(*(gm_tuqc9k0g5qf5e *)gm_out))[16] = 1;
            goto gm_fdone;
        }
gm_lb2:;
        {
            uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)26ULL));
            if (!t49) {
                goto gm_lb3;
            }
            memset(&(*(gm_tuqc9k0g5qf5e *)gm_out), 0, sizeof (*(gm_tuqc9k0g5qf5e *)gm_out));
            goto gm_fdone;
        }
gm_lb3:;
        {
            void * t50 = gm_l0;
            void * t51 = gm_l2;
            gm_tl874t2atnlh3 t52 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t51) + 80));
            void * t53 = gm_l0;
            gm_t88rcucg1b7uk t54 = gm_l4;
            gm_b16_8 t55 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t53, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t56;
            GM_ST(gm_b16_8, ((uint8_t *)&t56 + 0), t55);
            gm_b16_8 t57 = gm_f_format_pbrbg1u((void *)NULL, cx, NULL, t56);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
            gm_b0_1 t59 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t50, t52, t58);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            memset(&(*(gm_tuqc9k0g5qf5e *)gm_out), 0, sizeof (*(gm_tuqc9k0g5qf5e *)gm_out));
            goto gm_fdone;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 607, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l6), 24);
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
__attribute__((aligned(4))) gm_b16_8 gm_f_declare_clause_params_7bqbscg(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_declare_clause_params_7bqbscg F;
    void * gm_l0; /* cx */
    void * gm_l1; /* c */
    gm_b16_8 gm_l2; /* params */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    gm_b16_8 gm_l8; /* name */
    gm_tl874t2atnlh3 gm_l9; /* at */
    uint32_t gm_l10; /* id */
    GM_STACK_CHECK(&F, 841u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tgsvmddj3e85e gm_l11;
    gm_trqfvmjtt4sij t7;
    gm_f_list_go2qg0b((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t7;
    gm_b16_8 t8 = gm_l2;
    gm_l4 = t8;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l5;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t12 = gm_l5;
                    void * t13 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t15 = gm_l5;
                    gm_t5v0c8ia6a5mo t16 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t13) + (uintptr_t)t15 * 56));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l11 + 0), t12);
                    GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l11 + 8), t16);
                }
                {
                    {
                        uint64_t t17 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
                        gm_l6 = t17;
                        memmove(((uint8_t *)&F.l7), (((uint8_t *)&gm_l11) + 8), 56);
                        uint64_t t18 = gm_l6;
                        void * t19 = gm_l1;
                        uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)t19) + 32) + 8));
                        uint8_t t21 = (t18 < t20);
                        if (t21) {
                            void * t22 = gm_l1;
                            void * t23 = GM_LD(void *, (((uint8_t *)t22) + 32));
                            uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t22) + 32) + 8));
                            uint64_t t25 = gm_l6;
                            if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_srcn0mgmph5u0oo, 544, 39);
                            gm_b16_8 t26 = GM_LD(gm_b16_8, (((uint8_t *)t23) + (uintptr_t)t25 * 32));
                            gm_l8 = t26;
                        } else {
                            gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                            gm_l8 = t27;
                        }
                        uint64_t t28 = gm_l6;
                        void * t29 = gm_l1;
                        uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t29) + 32) + 8));
                        uint8_t t31 = (t28 < t30);
                        if (t31) {
                            void * t32 = gm_l1;
                            void * t33 = GM_LD(void *, (((uint8_t *)t32) + 32));
                            uint64_t t34 = GM_LD(uint64_t, ((((uint8_t *)t32) + 32) + 8));
                            uint64_t t35 = gm_l6;
                            if ((uintptr_t)t35 >= (uintptr_t)(t34)) gm_trap_index((uintptr_t)t35, t34, gm_srcn0mgmph5u0oo, 545, 37);
                            gm_tl874t2atnlh3 t36 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t33) + (uintptr_t)t35 * 32) + 16));
                            gm_l9 = t36;
                        } else {
                            void * t37 = gm_l1;
                            gm_tl874t2atnlh3 t38 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t37) + 56));
                            gm_l9 = t38;
                        }
                        void * t39 = gm_l0;
                        gm_b16_8 t40 = gm_l8;
                        gm_t88rcucg1b7uk t41 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l7) + 16));
                        gm_tl874t2atnlh3 t42 = gm_l9;
                        uint32_t t43 = gm_f_new_local_003h9es((void *)NULL, cx, NULL, t39, t40, t41, ((uint8_t)0), t42);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l10 = t43;
                        void * t44 = gm_l0;
                        void * t45 = GM_LD(void *, ((uint8_t *)t44));
                        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t44) + 8));
                        uint32_t t47 = gm_l10;
                        if ((uintptr_t)t47 >= (uintptr_t)(t46)) gm_trap_index((uintptr_t)t47, t46, gm_srcn0mgmph5u0oo, 547, 9);
                        gm_t9qkh0rsooc8d t48;
                        GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_t9qkh0rsooc8d, ((((uint8_t *)t45) + (uintptr_t)t47 * 40) + 36), t48);
                        gm_b16_8 t49 = gm_l8;
                        gm_b16_8 t50;
                        GM_ST(void *, (uint8_t *)&t50, (void *)(gm_sfdbfrv46lihd));
                        GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(1));
                        uint8_t t51 = (!gm_eq0iqiubfm7e(((uint8_t *)&t49), ((uint8_t *)&t50)));
                        if (t51) {
                            void * t52 = gm_l0;
                            gm_b16_8 t53 = gm_l8;
                            uint32_t t54 = gm_l10;
                            gm_tl874t2atnlh3 t55 = gm_l9;
                            gm_ta6d02vm4prht t56;
                            memset(&t56, 0, sizeof t56);
                            GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t56 + 8), t54);
                            gm_b0_1 t57 = gm_f_declare_3l5mhoj((void *)NULL, cx, NULL, t52, t53, &t56, t55);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t58 = (void *)((uint8_t *)&F.l3);
                        uint32_t t59 = gm_l10;
                        gm_b0_1 t60 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t58, t59);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 543, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t61 = gm_l5;
            uint64_t r62; bool o63 = __builtin_add_overflow(t61, ((uint64_t)1ULL), &r62);
            uint64_t t64 = r62;
            gm_l5 = t64;
        }
    }
gm_lb1:;
    gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    F.ret = t65;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_default_clause_fn_pe563p0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3, gm_t88rcucg1b7uk a4, const void * a5, void * a6, uint64_t a7) {
    struct gm_fr_default_clause_fn_pe563p0 F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* name */
    gm_tl874t2atnlh3 gm_l2; /* span */
    gm_b16_8 gm_l3; /* params */
    gm_t88rcucg1b7uk gm_l4; /* ret */
    void * gm_l6; /* d */
    uint64_t gm_l7; /* module */
    uint32_t gm_l8; /* fn_id */
    gm_b16_8 gm_l9; /* ids */
    void * gm_l10; /* body */
    GM_STACK_CHECK(&F, 805u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l6 = a6;
    gm_l7 = a7;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    gm_b16_8 t4 = gm_l1;
    gm_tl874t2atnlh3 t5 = gm_l2;
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t6) + 392));
    gm_b16_8 t8 = gm_l3;
    gm_t88rcucg1b7uk t9 = gm_l4;
    gm_t9qkh0rsooc8d t10;
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)2ULL));
    gm_tnpifv20irnph t11 = gm_f_empty_effects_r0iv3pv();
    uint32_t t12 = gm_f_new_nested_fn_r5u4ioo((void *)NULL, cx, NULL, t3, t10, t4, t5, t7, t8, t9, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t12;
    void * t13 = gm_l0;
    uint32_t t14 = gm_l8;
    gm_t88rcucg1b7uk t15 = gm_l4;
    gm_tnpifv20irnph t16 = gm_f_empty_effects_r0iv3pv();
    gm_b0_1 t17 = gm_f_enter_fn_vo5kel1((void *)NULL, cx, NULL, t13, t14, t15, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t18 = gm_l0;
        gm_tnqmlaad6uchl t19 = GM_LD(gm_tnqmlaad6uchl, ((uint8_t *)a5));
        gm_t403eokj7ifg9 t20;
        GM_ST(uint8_t, (uint8_t *)&t20 + 113, 0);
        GM_ST(uint16_t, (uint8_t *)&t20 + 114, 0);
        GM_ST(uint32_t, (uint8_t *)&t20 + 116, 0);
        GM_ST(gm_tnqmlaad6uchl, ((uint8_t *)&t20), t19);
        ((uint8_t *)&t20)[112] = 1;
        GM_ST(gm_t403eokj7ifg9, (((uint8_t *)t18) + 184), t20);
    }
    void * t21 = gm_l0;
    gm_b16_8 t22 = gm_l3;
    gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
    gm_tl874t2atnlh3 t24 = gm_l2;
    gm_b16_8 t25 = gm_f_default_clause_params_s132h0h((void *)NULL, cx, NULL, t21, t23, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t25;
    void * t26 = gm_l0;
    void * t27 = gm_l6;
    uint64_t t28 = gm_l7;
    gm_t88rcucg1b7uk t29 = gm_l4;
    void * t30 = gm_f_default_clause_value_9dh5kam((void *)NULL, cx, NULL, t26, t27, t28, t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t30;
    {
        void * t31 = gm_l0;
        gm_f_exit_fn_kj6vbu8((void *)&F.l11, t31);
    }
    void * t32 = gm_l0;
    void * t33 = (void *)(((uint8_t *)t32) + 64);
    gm_b16_8 t34 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 16));
    gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
    gm_b0_1 t36 = gm_f_extend_43vto3v((void *)NULL, cx, NULL, t33, t35);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t37 = gm_l0;
    void * t38 = GM_LD(void *, (((uint8_t *)t37) + 384));
    void * t39 = GM_LD(void *, (((uint8_t *)t38) + 384));
    uint64_t t40 = GM_LD(uint64_t, ((((uint8_t *)t38) + 384) + 8));
    uint32_t t41 = gm_l8;
    if ((uintptr_t)t41 >= (uintptr_t)(t40)) gm_trap_index((uintptr_t)t41, t40, gm_srcn0mgmph5u0oo, 520, 5);
    void * t42 = gm_l0;
    gm_t9805qtonbsag t43 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t42) + 160));
    GM_ST(gm_t9805qtonbsag, ((((uint8_t *)t39) + (uintptr_t)t41 * 64) + 48), t43);
    {
        void * t44 = gm_l0;
        void * t45 = (void *)(((uint8_t *)t44) + 960);
        uint32_t t46 = gm_l8;
        gm_b16_8 t47 = gm_l9;
        gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        void * t49 = gm_l10;
        gm_tl93vjpcesj48 t50;
        GM_ST(uint32_t, (uint8_t *)&t50 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t50 + 0), t46);
        GM_ST(gm_b16_8, ((uint8_t *)&t50 + 8), t47);
        GM_ST(gm_b16_8, ((uint8_t *)&t50 + 24), t48);
        GM_ST(void *, ((uint8_t *)&t50 + 40), t49);
        gm_b0_1 t51 = gm_f_push_jd7smj6((void *)NULL, cx, NULL, t45, &t50);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t52 = gm_l8;
    F.ret = t52;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_default_clause_params_s132h0h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_default_clause_params_s132h0h F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* params */
    gm_tl874t2atnlh3 gm_l2; /* span */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 273u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_trqfvmjtt4sij t7;
    gm_f_list_go2qg0b((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t7;
    gm_b16_8 t8 = gm_l1;
    gm_l4 = t8;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l5;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t14 = gm_l5;
                {
                    {
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)t12) + (uintptr_t)t14 * 56), 56);
                        void * t15 = (void *)((uint8_t *)&F.l3);
                        void * t16 = gm_l0;
                        gm_b16_8 t17;
                        GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sfdbfrv46lihd));
                        GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(1));
                        gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l6) + 16));
                        gm_tl874t2atnlh3 t19 = gm_l2;
                        uint32_t t20 = gm_f_new_local_003h9es((void *)NULL, cx, NULL, t16, t17, t18, ((uint8_t)0), t19);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t21 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t15, t20);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 528, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t22 = gm_l5;
            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
            uint64_t t25 = r23;
            gm_l5 = t25;
        }
    }
gm_lb1:;
    gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    F.ret = t26;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void * gm_f_default_clause_value_9dh5kam(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void * gm_f_fiber_intrinsic_os7v2ur(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_fiber_intrinsic_os7v2ur F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* args */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* tys */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    void * gm_l9; /* f */
    void * gm_l10; /* fv */
    gm_t88rcucg1b7uk gm_l11; /* ft */
    gm_t88rcucg1b7uk gm_l15; /* a */
    void * gm_l16; /* av */
    gm_t88rcucg1b7uk gm_l17; /* stack_ty */
    void * gm_l18; /* sv */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    gm_tiilmfd16v3fc gm_l22; /* e */
    uint8_t gm_l23; /* own */
    gm_tiilmfd16v3fc gm_l25; /* o */
    gm_tnpifv20irnph gm_l26; /* set */
    GM_STACK_CHECK(&F, 1911u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l28;
    gm_t53at80pfdus3 gm_l29;
    uint8_t gm_l30;
    gm_t53at80pfdus3 gm_l31;
    {
        void * t24 = gm_l0;
        void * t25 = GM_LD(void *, (((uint8_t *)t24) + 384));
        void * t26 = (void *)(((uint8_t *)t25) + 8);
        gm_l3 = t26;
        void * t27 = gm_l0;
        uint8_t t28 = gm_f_in_ctl_clause_f2fv82c(t27);
        uint8_t t29 = (uint8_t)!t28;
        if (t29) {
            gm_l28 = ((uint8_t)1);
        } else {
            void * t30 = gm_l0;
            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)t30) + 148));
            gm_l28 = t31;
        }
        uint8_t t32 = gm_l28;
        if (t32) {
            void * t33 = gm_l0;
            gm_tl874t2atnlh3 t34 = gm_l2;
            gm_b16_8 t35;
            GM_ST(void *, (uint8_t *)&t35, (void *)(gm_smoi1nh7b1b6o));
            GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(64));
            gm_b0_1 t36 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t33, t34, t35);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        gm_trqfvmjtt4sij t37;
        gm_f_list_vp1djv1((void *)&t37, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t37;
        gm_b16_8 t38 = gm_l1;
        gm_l5 = t38;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t39 = gm_l6;
                uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t41 = (t39 < t40);
                if (!t41) {
                    goto gm_lb1;
                }
                {
                    void * t42 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t44 = gm_l6;
                    {
                        {
                            memmove(((uint8_t *)&F.l7), (((uint8_t *)t42) + (uintptr_t)t44 * 152), 152);
                            {
                                {
                                    uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
                                    uint8_t t46 = (uint8_t)(t45 == ((uint8_t)0ULL));
                                    if (!t46) {
                                        goto gm_lb7;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l8), (((uint8_t *)&F.l7) + 8), 96);
                                    }
                                    {
                                        void * t47 = (void *)((uint8_t *)&F.l4);
                                        gm_b0_1 t48 = gm_f_push_d943vgp((void *)NULL, cx, NULL, t47, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l8)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb6;
                                }
gm_lb7:;
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 650, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t49 = gm_l6;
                uint64_t r50; bool o51 = __builtin_add_overflow(t49, ((uint64_t)1ULL), &r50);
                uint64_t t52 = r50;
                gm_l6 = t52;
            }
        }
gm_lb1:;
        uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
        uint8_t t54 = (!(t53 == ((uint64_t)3ULL)));
        if (t54) {
            void * t55 = gm_l0;
            gm_tl874t2atnlh3 t56 = gm_l2;
            gm_b16_8 t57;
            GM_ST(void *, (uint8_t *)&t57, (void *)(gm_sh5prd89hpoup));
            GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(84));
            gm_b0_1 t58 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t55, t56, t57);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t59 = gm_l0;
            void * t60 = GM_LD(void *, (((uint8_t *)t59) + 384));
            gm_tl874t2atnlh3 t61 = gm_l2;
            void * t62 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t60, t61);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t62;
            goto gm_fret;
        }
    }
    {
        void * t63 = GM_LD(void *, ((uint8_t *)&F.l4));
        uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t64, gm_srcn0mgmph5u0oo, 657, 11);
        void * t65 = (void *)(((uint8_t *)t63) + (uintptr_t)((uint64_t)0ULL) * 96);
        gm_l9 = t65;
        void * t66 = gm_l0;
        void * t67 = gm_l9;
        gm_tkn42u7na3t81 t68;
        memset(&t68, 0, sizeof t68);
        void * t69 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t66, t67, t68);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t69;
        void * t70 = gm_l0;
        void * t71 = (void *)(((uint8_t *)t70) + 440);
        void * t72 = gm_l0;
        void * t73 = GM_LD(void *, (((uint8_t *)t72) + 384));
        void * t74 = gm_l10;
        gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t74));
        gm_t88rcucg1b7uk t76 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t71, t73, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t76;
        memset(&F.l12, 0, sizeof F.l12);
        {
            {
                {
                    void * t77 = gm_l3;
                    gm_t88rcucg1b7uk t78 = gm_l11;
                    gm_f_kind_jcnt4hm((void *)&gm_l29, t77, GM_CONV(gm_csguankko4lmhd, t78));
                }
                uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                uint8_t t80 = (uint8_t)(t79 == ((uint8_t)16ULL));
                if (!t80) {
                    goto gm_lb9;
                }
                {
                    memmove(((uint8_t *)&F.l13), (((uint8_t *)&gm_l29) + 8), 48);
                }
                {
                    {
                        uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&F.l13) + 8));
                        uint8_t t82 = ((t81 == ((uint64_t)1ULL)));
                        if (!t82) {
                            goto gm_lb11;
                        }
                        {
                            void * t83 = gm_l3;
                            gm_t88rcucg1b7uk t84 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l13) + 16));
                            gm_t53at80pfdus3 t85;
                            gm_f_kind_jcnt4hm((void *)&t85, t83, GM_CONV(gm_csguankko4lmhd, t84));
                            uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&t85) + 0));
                            uint8_t t87 = (uint8_t)((t86 == ((uint8_t)5ULL)));
                            if (!t87) {
                                goto gm_lb11;
                            }
                        }
                        uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 40));
                        uint8_t t89 = (uint8_t)!t88;
                        if (!t89) {
                            goto gm_lb11;
                        }
                        {
                            gm_tddtjfggdat0d t90 = GM_LD(gm_tddtjfggdat0d, ((uint8_t *)&F.l13));
                            GM_ST(uint8_t, (uint8_t *)&F.l12 + 49, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l12 + 50, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l12 + 52, 0);
                            GM_ST(gm_tddtjfggdat0d, ((uint8_t *)&F.l12), t90);
                            ((uint8_t *)&F.l12)[48] = 1;
                        }
                        goto gm_lb10;
                    }
gm_lb11:;
                }
gm_lb10:;
                goto gm_lb8;
            }
gm_lb9:;
        }
gm_lb8:;
        uint8_t t91 = (uint8_t)((((uint8_t *)&F.l12))[48] != 0);
        if (t91) {
            memmove(((uint8_t *)&F.l14), ((uint8_t *)&F.l12), 48);
        } else {
            void * t92 = gm_l3;
            gm_t88rcucg1b7uk t93 = gm_l11;
            uint8_t t94 = gm_f_is_error_8k27gd1(t92, GM_CONV(gm_csguankko4lmhd, t93));
            if (t94) {
                void * t95 = gm_l0;
                void * t96 = GM_LD(void *, (((uint8_t *)t95) + 384));
                gm_tl874t2atnlh3 t97 = gm_l2;
                void * t98 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t96, t97);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t98;
                goto gm_fret;
            }
            void * t99 = gm_l0;
            void * t100 = gm_l9;
            gm_tl874t2atnlh3 t101 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t100) + 80));
            void * t102 = gm_l0;
            gm_t88rcucg1b7uk t103 = gm_l11;
            gm_b16_8 t104 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t102, t103);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t105;
            GM_ST(gm_b16_8, ((uint8_t *)&t105 + 0), t104);
            gm_b16_8 t106 = gm_f_format_pskrfl8((void *)NULL, cx, NULL, t105);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
            gm_b0_1 t108 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t99, t101, t107);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t109 = gm_l0;
            void * t110 = GM_LD(void *, (((uint8_t *)t109) + 384));
            gm_tl874t2atnlh3 t111 = gm_l2;
            void * t112 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t110, t111);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t112;
            goto gm_fret;
        }
    }
    {
        void * t113 = GM_LD(void *, ((uint8_t *)&F.l14));
        uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t114)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t114, gm_srcn0mgmph5u0oo, 669, 10);
        gm_t88rcucg1b7uk t115 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t113) + (uintptr_t)((uint64_t)0ULL) * 4));
        gm_l15 = t115;
        void * t116 = gm_l3;
        gm_t88rcucg1b7uk t117 = gm_l15;
        gm_f_kind_jcnt4hm((void *)&gm_l31, t116, GM_CONV(gm_csguankko4lmhd, t117));
        {
            {
                uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)&gm_l31) + 0));
                uint8_t t119 = (uint8_t)(t118 == ((uint8_t)15ULL));
                if (!t119) {
                    goto gm_lb13;
                }
                gm_l30 = ((uint8_t)1);
                goto gm_lb12;
            }
gm_lb13:;
            {
                uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)&gm_l31) + 0));
                uint8_t t121 = (uint8_t)(t120 == ((uint8_t)25ULL));
                if (!t121) {
                    goto gm_lb14;
                }
                gm_l30 = ((uint8_t)1);
                goto gm_lb12;
            }
gm_lb14:;
            {
                gm_l30 = ((uint8_t)0);
                goto gm_lb12;
            }
gm_lb15:;
            gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 670, 8);
        }
gm_lb12:;
        uint8_t t122 = gm_l30;
        if (t122) {
            void * t123 = gm_l0;
            void * t124 = GM_LD(void *, ((uint8_t *)&F.l4));
            uint64_t t125 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t125)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t125, gm_srcn0mgmph5u0oo, 671, 18);
            gm_tl874t2atnlh3 t126 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t124) + (uintptr_t)((uint64_t)1ULL) * 96) + 80));
            void * t127 = gm_l0;
            gm_t88rcucg1b7uk t128 = gm_l15;
            gm_b16_8 t129 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t127, t128);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t130;
            GM_ST(gm_b16_8, ((uint8_t *)&t130 + 0), t129);
            gm_b16_8 t131 = gm_f_format_jb19283((void *)NULL, cx, NULL, t130);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t132 = GM_LD(gm_b16_8, ((uint8_t *)&t131));
            gm_b0_1 t133 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t123, t126, t132);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t134 = gm_l0;
        void * t135 = gm_l0;
        void * t136 = GM_LD(void *, ((uint8_t *)&F.l4));
        uint64_t t137 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t137)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t137, gm_srcn0mgmph5u0oo, 673, 30);
        void * t138 = (void *)(((uint8_t *)t136) + (uintptr_t)((uint64_t)1ULL) * 96);
        gm_t88rcucg1b7uk t139 = gm_l15;
        gm_tkn42u7na3t81 t140;
        GM_ST(uint8_t, (uint8_t *)&t140 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t140 + 6, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t140), t139);
        ((uint8_t *)&t140)[4] = 1;
        void * t141 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t135, t138, t140);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t142 = gm_l15;
        void * t143 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t134, t141, t142);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l16 = t143;
        void * t144 = gm_l3;
        void * t145 = gm_l3;
        gm_t88rcucg1b7uk t146 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t145, ((uint8_t)0), ((uint16_t)8ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t147 = gm_f_slice_5dt9121((void *)NULL, cx, NULL, t144, ((uint8_t)0), t146);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l17 = t147;
        void * t148 = gm_l0;
        void * t149 = gm_l0;
        void * t150 = GM_LD(void *, ((uint8_t *)&F.l4));
        uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
        if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t151)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t151, gm_srcn0mgmph5u0oo, 675, 30);
        void * t152 = (void *)(((uint8_t *)t150) + (uintptr_t)((uint64_t)2ULL) * 96);
        gm_t88rcucg1b7uk t153 = gm_l17;
        gm_tkn42u7na3t81 t154;
        GM_ST(uint8_t, (uint8_t *)&t154 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t154 + 6, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t154), t153);
        ((uint8_t *)&t154)[4] = 1;
        void * t155 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t149, t152, t154);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t156 = gm_l17;
        void * t157 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t148, t155, t156);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l18 = t157;
    }
    {
        gm_trqfvmjtt4sij t158;
        gm_f_list_084fcd6((void *)&t158, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l19 = t158;
        gm_b16_8 t159 = GM_LD(gm_b16_8, (((uint8_t *)&F.l14) + 24));
        gm_l20 = t159;
        gm_l21 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t160 = gm_l21;
                uint64_t t161 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                uint8_t t162 = (t160 < t161);
                if (!t162) {
                    goto gm_lb16;
                }
                {
                    void * t163 = GM_LD(void *, ((uint8_t *)&gm_l20));
                    uint64_t t164 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                    uint64_t t165 = gm_l21;
                    {
                        {
                            memmove(((uint8_t *)&gm_l22), (((uint8_t *)t163) + (uintptr_t)t165 * 24), 24);
                            gm_l23 = ((uint8_t)0);
                            {
                                {
                                    {
                                        void * t166 = gm_l0;
                                        uint8_t t167 = (uint8_t)(((((uint8_t *)t166) + 184))[112] != 0);
                                        if (!t167) {
                                            goto gm_lb22;
                                        }
                                        memmove(((uint8_t *)&F.l24), (((uint8_t *)t166) + 184), 112);
                                    }
                                    uint8_t t168 = (uint8_t)(((((uint8_t *)&F.l24) + 80))[24] != 0);
                                    if (!t168) {
                                        goto gm_lb22;
                                    }
                                    {
                                        memmove(((uint8_t *)&gm_l25), (((uint8_t *)&F.l24) + 80), 24);
                                    }
                                    void * t169 = (void *)((uint8_t *)&gm_l25);
                                    void * t170 = (void *)((uint8_t *)&gm_l22);
                                    int32_t t171 = gm_f_cmp_ref_8ntrqll(t169, t170);
                                    uint8_t t172 = ((t171 == ((int32_t)0LL)));
                                    if (!t172) {
                                        goto gm_lb22;
                                    }
                                    gm_l23 = ((uint8_t)1);
                                    goto gm_lb21;
                                }
gm_lb22:;
                            }
gm_lb21:;
                            uint8_t t173 = gm_l23;
                            uint8_t t174 = (uint8_t)!t173;
                            if (t174) {
                                void * t175 = (void *)((uint8_t *)&F.l19);
                                gm_b0_1 t176 = gm_f_push_d1r4h19((void *)NULL, cx, NULL, t175, &(*(gm_tiilmfd16v3fc *)((uint8_t *)&gm_l22)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb19;
                        }
gm_lb20:;
                        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 679, 5);
                    }
gm_lb19:;
                }
gm_lb18:;
                uint64_t t177 = gm_l21;
                uint64_t r178; bool o179 = __builtin_add_overflow(t177, ((uint64_t)1ULL), &r178);
                uint64_t t180 = r178;
                gm_l21 = t180;
            }
        }
gm_lb16:;
        gm_b16_8 t181 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
        gm_b16_8 t182 = GM_LD(gm_b16_8, ((uint8_t *)&t181));
        gm_tnpifv20irnph t183 = gm_f_effect_set_vtcpipr((void *)NULL, cx, NULL, t182);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l26 = t183;
        void * t184 = gm_l0;
        void * t185 = (void *)((uint8_t *)&gm_l26);
        gm_tl874t2atnlh3 t186 = gm_l2;
        gm_b0_1 t187 = gm_f_record_effects_0eel5vu((void *)NULL, cx, NULL, t184, t185, t186);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t188;
        gm_f_list_vp1djv1_2((void *)&t188, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l27 = t188;
        void * t189 = (void *)((uint8_t *)&F.l27);
        void * t190 = gm_l10;
        gm_b0_1 t191 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t189, &(*(gm_th7vjdre624ls *)((uint8_t *)t190)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t192 = (void *)((uint8_t *)&F.l27);
        void * t193 = gm_l16;
        gm_b0_1 t194 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t192, &(*(gm_th7vjdre624ls *)((uint8_t *)t193)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t195 = (void *)((uint8_t *)&F.l27);
        void * t196 = gm_l18;
        gm_b0_1 t197 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t195, &(*(gm_th7vjdre624ls *)((uint8_t *)t196)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t198 = gm_l3;
        void * t199 = gm_l3;
        gm_t88rcucg1b7uk t200 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t199);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t53at80pfdus3 t201;
        memset(&t201, 0, sizeof t201);
        GM_ST(uint8_t, ((uint8_t *)&t201 + 0), ((uint8_t)18ULL));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t201 + 8), t200);
        gm_t88rcucg1b7uk t202 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t198, &t201);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t203 = GM_LD(gm_b16_8, ((uint8_t *)&F.l27));
        gm_t8588ma2cr9d7 t204;
        GM_ST(uint8_t, (uint8_t *)&t204 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t204 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t204 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t204 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t204 + 0), ((uint8_t)77ULL));
        gm_t9q8lhljes74c t205;
        GM_ST(uint32_t, (uint8_t *)&t205 + 12, 0);
        GM_ST(gm_t8588ma2cr9d7, ((uint8_t *)&t205 + 0), t204);
        GM_ST(gm_b16_8, ((uint8_t *)&t205 + 16), t203);
        gm_tl874t2atnlh3 t206 = gm_l2;
        gm_tmun1frmr8p8u t207;
        GM_ST(uint8_t, (uint8_t *)&t207 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t207 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t207 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t207 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t207 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t207 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t207 + 0), ((uint8_t)32ULL));
        GM_ST(gm_t9q8lhljes74c, ((uint8_t *)&t207 + 8), t205);
        void * t208 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t202, &t207, t206);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t208;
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
inline __attribute__((aligned(4))) void * gm_f_find_clause_ar0ta3q(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_clause_ar0ta3q F;
    void * gm_l0; /* lit */
    gm_b16_8 gm_l1; /* name */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 226u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = ((uint64_t)0ULL);
    void * t7 = gm_l0;
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t7) + 8) + 8));
    gm_l2 = t8;
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = gm_l2;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t12 = gm_l3;
                        gm_l4 = t12;
                        void * t13 = gm_l0;
                        void * t14 = GM_LD(void *, (((uint8_t *)t13) + 8));
                        uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 8) + 8));
                        uint64_t t16 = gm_l4;
                        if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srcn0mgmph5u0oo, 486, 12);
                        gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)t14) + (uintptr_t)t16 * 72));
                        gm_b16_8 t18 = gm_l1;
                        uint8_t t19 = (gm_eq0iqiubfm7e(((uint8_t *)&t17), ((uint8_t *)&t18)));
                        if (t19) {
                            void * t20 = gm_l0;
                            void * t21 = GM_LD(void *, (((uint8_t *)t20) + 8));
                            uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t20) + 8) + 8));
                            uint64_t t23 = gm_l4;
                            if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srcn0mgmph5u0oo, 486, 55);
                            void * t24 = (void *)(((uint8_t *)t21) + (uintptr_t)t23 * 72);
                            F.ret = t24;
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 485, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t25 = gm_l3;
            uint64_t r26; bool o27 = __builtin_add_overflow(t25, ((uint64_t)1ULL), &r26);
            uint64_t t28 = r26;
            gm_l3 = t28;
        }
    }
gm_lb1:;
    F.ret = ((void *)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_handler_clauses_mvttmfg(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, gm_tkn42u7na3t81 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_handler_clauses_mvttmfg F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* hid */
    void * gm_l2; /* lit */
    gm_tkn42u7na3t81 gm_l3; /* with_expect */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_tiilmfd16v3fc gm_l5; /* eref */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    void * gm_l11; /* found */
    gm_tep2drsl9408b gm_l12; /* sig */
    void * gm_l14; /* c */
    void * gm_l15; /* d */
    GM_STACK_CHECK(&F, 846u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l16;
    uint8_t gm_l17;
    {
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 384));
        void * t21 = GM_LD(void *, (((uint8_t *)t20) + 504));
        uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t20) + 504) + 8));
        uint32_t t23 = gm_l1;
        if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srcn0mgmph5u0oo, 365, 13);
        memmove(((uint8_t *)&gm_l5), (((uint8_t *)t21) + (uintptr_t)t23 * 40), 24);
    }
    {
        void * t24 = gm_l0;
        void * t25 = GM_LD(void *, (((uint8_t *)t24) + 384));
        void * t26 = GM_LD(void *, (((uint8_t *)t25) + 1048));
        uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)t25) + 1048) + 8));
        uint32_t t28 = GM_LD(uint32_t, ((uint8_t *)&gm_l5));
        if ((uintptr_t)t28 >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)t28, t27, gm_srcn0mgmph5u0oo, 366, 13);
        memmove(((uint8_t *)&F.l6), (((uint8_t *)t26) + (uintptr_t)t28 * 56), 56);
    }
    {
        gm_trqfvmjtt4sij t29;
        gm_f_list_go2qg0b((void *)&t29, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t29;
    }
    gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 40));
    gm_l8 = t30;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t31 = gm_l9;
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t33 = (t31 < t32);
            if (!t33) {
                goto gm_lb1;
            }
            {
                void * t34 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t36 = gm_l9;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l10), (((uint8_t *)t34) + (uintptr_t)t36 * 56), 56);
                        }
                        void * t37 = gm_l2;
                        gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                        void * t39 = gm_f_find_clause_ar0ta3q(t37, t38);
                        gm_l11 = t39;
                        {
                            {
                                {
                                    {
                                        uint8_t t40 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l11)) != 0);
                                        if (t40) {
                                            goto gm_lb9;
                                        }
                                        gm_l16 = ((uint8_t)1);
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        gm_l16 = ((uint8_t)0);
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 370, 12);
                                }
gm_lb8:;
                                uint8_t t41 = gm_l16;
                                if (!t41) {
                                    goto gm_lb7;
                                }
                                {
                                    {
                                        uint8_t t42 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l10) + 48)) != 0);
                                        if (t42) {
                                            goto gm_lb12;
                                        }
                                        gm_l17 = ((uint8_t)1);
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                    {
                                        gm_l17 = ((uint8_t)0);
                                        goto gm_lb11;
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 370, 30);
                                }
gm_lb11:;
                                uint8_t t43 = gm_l17;
                                if (!t43) {
                                    goto gm_lb7;
                                }
                                void * t44 = gm_l0;
                                gm_tl874t2atnlh3 t45 = gm_l4;
                                gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                                gm_tnpifv20irnph t47;
                                GM_ST(gm_b16_8, ((uint8_t *)&t47 + 0), t46);
                                gm_b16_8 t48 = gm_f_format_tv3i6qj((void *)NULL, cx, NULL, t47);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&t48));
                                gm_b0_1 t50 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t44, t45, t49);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb3;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        {
                            void * t51 = gm_l0;
                            void * t52 = GM_LD(void *, (((uint8_t *)t51) + 384));
                            void * t53 = (void *)((uint8_t *)&gm_l5);
                            void * t54 = (void *)((uint8_t *)&F.l10);
                            gm_f_clause_signature_9v4rkv8((void *)&gm_l12, (void *)NULL, cx, NULL, t52, t53, t54);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            gm_t9qkh0rsooc8d t55 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l10) + 16));
                            uint32_t t56 = gm_l1;
                            gm_t9805qtonbsag t57;
                            GM_ST(uint8_t, (uint8_t *)&t57 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t57 + 6, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t57), t56);
                            ((uint8_t *)&t57)[4] = 1;
                            gm_t9805qtonbsag t58;
                            memset(&t58, 0, sizeof t58);
                            gm_tkn42u7na3t81 t59 = gm_l3;
                            gm_tjvtgq0p0sehv t60;
                            memset(&t60, 0, sizeof t60);
                            gm_tkn42u7na3t81 t61;
                            memset(&t61, 0, sizeof t61);
                            void * t62 = gm_l0;
                            void * t63 = GM_LD(void *, (((uint8_t *)t62) + 384));
                            void * t64 = GM_LD(void *, (((uint8_t *)t63) + 504));
                            uint64_t t65 = GM_LD(uint64_t, ((((uint8_t *)t63) + 504) + 8));
                            uint32_t t66 = gm_l1;
                            if ((uintptr_t)t66 >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)t66, t65, gm_srcn0mgmph5u0oo, 375, 115);
                            gm_tiilmfd16v3fc t67 = GM_LD(gm_tiilmfd16v3fc, (((uint8_t *)t64) + (uintptr_t)t66 * 40));
                            gm_tqu3m2l3n8mnc t68;
                            GM_ST(uint8_t, (uint8_t *)&t68 + 25, 0);
                            GM_ST(uint16_t, (uint8_t *)&t68 + 26, 0);
                            GM_ST(uint32_t, (uint8_t *)&t68 + 28, 0);
                            GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t68), t67);
                            ((uint8_t *)&t68)[24] = 1;
                            GM_ST(uint8_t, (uint8_t *)&F.l13 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l13 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l13 + 28, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l13 + 0), t55);
                            GM_ST(gm_t9805qtonbsag, ((uint8_t *)&F.l13 + 4), t57);
                            GM_ST(gm_t9805qtonbsag, ((uint8_t *)&F.l13 + 12), t58);
                            GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&F.l13 + 20), t59);
                            GM_ST(gm_tjvtgq0p0sehv, ((uint8_t *)&F.l13 + 32), t60);
                            GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&F.l13 + 72), t61);
                            GM_ST(gm_tqu3m2l3n8mnc, ((uint8_t *)&F.l13 + 80), t68);
                        }
                        {
                            {
                                uint8_t t69 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l11)) != 0);
                                if (!t69) {
                                    goto gm_lb15;
                                }
                                void * t70 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                gm_l14 = t70;
                                void * t71 = (void *)((uint8_t *)&F.l7);
                                void * t72 = gm_l0;
                                void * t73 = gm_l14;
                                gm_b16_8 t74 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                                gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l12) + 16));
                                uint32_t t76 = gm_f_clause_fn_qrr198q((void *)NULL, cx, NULL, t72, t73, t74, t75, &(*(gm_tnqmlaad6uchl *)((uint8_t *)&F.l13)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t77 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t71, t76);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb14;
                            }
gm_lb15:;
                            {
                                {
                                    uint8_t t78 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l10) + 48)) != 0);
                                    if (!t78) {
                                        goto gm_lb17;
                                    }
                                    void * t79 = GM_LD(void *, (((uint8_t *)&F.l10) + 48));
                                    gm_l15 = t79;
                                    void * t80 = (void *)((uint8_t *)&F.l7);
                                    void * t81 = gm_l0;
                                    gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                                    gm_tl874t2atnlh3 t83 = gm_l4;
                                    gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                                    gm_t88rcucg1b7uk t85 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l12) + 16));
                                    void * t86 = gm_l15;
                                    uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 16));
                                    uint32_t t88 = gm_f_default_clause_fn_pe563p0((void *)NULL, cx, NULL, t81, t82, t83, t84, t85, &(*(gm_tnqmlaad6uchl *)((uint8_t *)&F.l13)), t86, t87);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t89 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t80, t88);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb16;
                                }
gm_lb17:;
                            }
gm_lb16:;
                        }
gm_lb14:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 368, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t90 = gm_l9;
            uint64_t r91; bool o92 = __builtin_add_overflow(t90, ((uint64_t)1ULL), &r91);
            uint64_t t93 = r91;
            gm_l9 = t93;
        }
    }
gm_lb1:;
    void * t94 = gm_l0;
    void * t95 = GM_LD(void *, (((uint8_t *)t94) + 384));
    void * t96 = GM_LD(void *, (((uint8_t *)t95) + 504));
    uint64_t t97 = GM_LD(uint64_t, ((((uint8_t *)t95) + 504) + 8));
    uint32_t t98 = gm_l1;
    if ((uintptr_t)t98 >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)t98, t97, gm_srcn0mgmph5u0oo, 382, 5);
    gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
    GM_ST(gm_b16_8, ((((uint8_t *)t96) + (uintptr_t)t98 * 40) + 24), t99);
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
inline __attribute__((aligned(4))) void * gm_f_handler_lit_u1lbff2(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_handler_lit_u1lbff2 F;
    void * gm_l0; /* e */
    void * gm_l1; /* inner */
    void * gm_l2; /* lit */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * gm_l3;
    void * t6 = gm_l0;
    {
        {
            uint8_t t7 = GM_LD(uint8_t, ((((uint8_t *)t6) + 8) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)9ULL));
            if (!t8) {
                goto gm_lb2;
            }
            void * t9 = GM_LD(void *, ((((uint8_t *)t6) + 8) + 8));
            gm_l1 = t9;
            void * t10 = gm_l1;
            void * t11 = gm_f_handler_lit_u1lbff2(t10);
            gm_l3 = t11;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)t6) + 8) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)36ULL));
            if (!t13) {
                goto gm_lb3;
            }
            void * t14 = GM_LD(void *, ((((uint8_t *)t6) + 8) + 8));
            gm_l2 = t14;
            void * t15 = gm_l2;
            gm_l3 = t15;
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_l3 = ((void *)0);
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 322, 68);
    }
gm_lb1:;
    void * t16 = gm_l3;
    F.ret = t16;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_handler_literal_avosuha(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_handler_literal_avosuha F;
    void * gm_l0; /* cx */
    void * gm_l1; /* lit */
    gm_tkn42u7na3t81 gm_l2; /* with_expect */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint32_t gm_l4; /* hid */
    GM_STACK_CHECK(&F, 345u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t9805qtonbsag gm_l5;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    gm_t9805qtonbsag t4 = gm_f_new_handler_literal_bv98g00((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l5))[4] != 0);
    if (t5) {
        uint32_t t6 = GM_LD(uint32_t, ((uint8_t *)&gm_l5));
        gm_l4 = t6;
    } else {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, (((uint8_t *)t7) + 384));
        gm_tl874t2atnlh3 t9 = gm_l3;
        void * t10 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t10;
        goto gm_fret;
    }
    void * t11 = gm_l0;
    uint32_t t12 = gm_l4;
    void * t13 = gm_l1;
    gm_tkn42u7na3t81 t14 = gm_l2;
    gm_tl874t2atnlh3 t15 = gm_l3;
    gm_b0_1 t16 = gm_f_handler_clauses_mvttmfg((void *)NULL, cx, NULL, t11, t12, t13, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t17 = gm_l0;
        void * t18 = GM_LD(void *, (((uint8_t *)t17) + 384));
        void * t19 = (void *)(((uint8_t *)t18) + 8);
        uint32_t t20 = gm_l4;
        gm_t53at80pfdus3 t21;
        memset(&t21, 0, sizeof t21);
        GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)25ULL));
        GM_ST(uint32_t, ((uint8_t *)&t21 + 8), t20);
        gm_t88rcucg1b7uk t22 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t19, &t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t23 = gm_l4;
        gm_tl874t2atnlh3 t24 = gm_l3;
        gm_tmun1frmr8p8u t25;
        memset(&t25, 0, sizeof t25);
        GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)27ULL));
        GM_ST(uint32_t, ((uint8_t *)&t25 + 8), t23);
        void * t26 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t22, &t25, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t26;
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
inline __attribute__((aligned(4))) uint8_t gm_f_in_ctl_clause_f2fv82c(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_in_ctl_clause_f2fv82c F;
    void * gm_l0; /* cx */
    GM_STACK_CHECK_SHALLOW(&F, 28u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    uint8_t gm_l3;
    void * t5 = gm_l0;
    uint8_t t6 = (uint8_t)(((((uint8_t *)t5) + 184))[112] != 0);
    if (t6) {
        memmove(((uint8_t *)&F.l1), (((uint8_t *)t5) + 184), 112);
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_t9qkh0rsooc8d t7 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l1));
    uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&t7) + 0));
    uint8_t t9 = (uint8_t)((t8 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t10;
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)2ULL));
    if (t9) {
        {
            {
                uint8_t t11 = (uint8_t)(((((uint8_t *)&F.l1) + 32))[32] != 0);
                if (t11) {
                    goto gm_lb2;
                }
                gm_l3 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l3 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 595, 34);
        }
gm_lb1:;
        uint8_t t12 = gm_l3;
        gm_l2 = t12;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t13 = gm_l2;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_installed_decls_2qshh8f(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tnpifv20irnph a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_installed_decls_2qshh8f F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* decls */
    gm_tnpifv20irnph gm_l2; /* set */
    gm_t88rcucg1b7uk gm_l3; /* t */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_tiilmfd16v3fc gm_l8; /* e */
    uint8_t gm_l9; /* found */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint32_t gm_l12; /* id */
    GM_STACK_CHECK(&F, 603u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_trqfvmjtt4sij t14;
    gm_f_list_go2qg0b((void *)&t14, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l5 = t14;
    gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
    gm_l6 = t15;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t16 = gm_l7;
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t21 = gm_l7;
                {
                    {
                        memmove(((uint8_t *)&gm_l8), (((uint8_t *)t19) + (uintptr_t)t21 * 24), 24);
                        gm_l9 = ((uint8_t)0);
                        gm_b16_8 t22 = gm_l1;
                        gm_l10 = t22;
                        gm_l11 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t23 = gm_l11;
                                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint8_t t25 = (t23 < t24);
                                if (!t25) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t26 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                    uint64_t t28 = gm_l11;
                                    {
                                        {
                                            uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)t26) + (uintptr_t)t28 * 4));
                                            gm_l12 = t29;
                                            void * t30 = gm_l0;
                                            void * t31 = GM_LD(void *, (((uint8_t *)t30) + 384));
                                            void * t32 = GM_LD(void *, (((uint8_t *)t31) + 544));
                                            uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t31) + 544) + 8));
                                            uint32_t t34 = gm_l12;
                                            if ((uintptr_t)t34 >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)t34, t33, gm_srcn0mgmph5u0oo, 193, 31);
                                            void * t35 = (void *)(((uint8_t *)t32) + (uintptr_t)t34 * 72);
                                            void * t36 = (void *)((uint8_t *)&gm_l8);
                                            int32_t t37 = gm_f_cmp_ref_8ntrqll(t35, t36);
                                            uint8_t t38 = ((t37 == ((int32_t)0LL)));
                                            if (t38) {
                                                void * t39 = (void *)((uint8_t *)&F.l5);
                                                uint32_t t40 = gm_l12;
                                                gm_b0_1 t41 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t39, t40);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l9 = ((uint8_t)1);
                                            }
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 192, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t42 = gm_l11;
                                uint64_t r43; bool o44 = __builtin_add_overflow(t42, ((uint64_t)1ULL), &r43);
                                uint64_t t45 = r43;
                                gm_l11 = t45;
                            }
                        }
gm_lb6:;
                        {
                            {
                                uint8_t t46 = gm_l9;
                                uint8_t t47 = (uint8_t)!t46;
                                if (!t47) {
                                    goto gm_lb12;
                                }
                                uint32_t t48 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                                uint8_t t49 = (!(t48 == ((uint32_t)0ULL)));
                                if (!t49) {
                                    goto gm_lb12;
                                }
                                void * t50 = gm_l0;
                                gm_tl874t2atnlh3 t51 = gm_l4;
                                void * t52 = gm_l0;
                                void * t53 = GM_LD(void *, (((uint8_t *)t52) + 384));
                                void * t54 = (void *)(((uint8_t *)t53) + 8);
                                uint32_t t55 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                                gm_b16_8 t56 = gm_f_effect_name_prpp0ip(t54, t55);
                                void * t57 = gm_l0;
                                gm_t88rcucg1b7uk t58 = gm_l3;
                                gm_b16_8 t59 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t57, t58);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6j6smj7qoctu t60;
                                GM_ST(gm_b16_8, ((uint8_t *)&t60 + 0), t56);
                                GM_ST(gm_b16_8, ((uint8_t *)&t60 + 16), t59);
                                gm_b16_8 t61 = gm_f_format_5ef4l11((void *)NULL, cx, NULL, &t60);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&t61));
                                gm_b0_1 t63 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t50, t51, t62);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb11;
                            }
gm_lb12:;
                        }
gm_lb11:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 190, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t64 = gm_l7;
            uint64_t r65; bool o66 = __builtin_add_overflow(t64, ((uint64_t)1ULL), &r65);
            uint64_t t67 = r65;
            gm_l7 = t67;
        }
    }
gm_lb1:;
    gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
    F.ret = t68;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_new_handler_literal_bv98g00(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_new_handler_literal_bv98g00 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* lit */
    gm_tiilmfd16v3fc gm_l2; /* eref */
    uint32_t gm_l4; /* hid */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint8_t gm_l8; /* known */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    int32_t gm_l12; /* n */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    GM_STACK_CHECK(&F, 1063u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqu3m2l3n8mnc gm_l16;
    {
        void * t17 = gm_l0;
        void * t18 = GM_LD(void *, (((uint8_t *)t17) + 384));
        void * t19 = gm_l0;
        uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)t19) + 392));
        void * t21 = gm_l1;
        void * t22 = GM_LD(void *, ((uint8_t *)t21));
        gm_f_resolve_effect_ref_bggirs2((void *)&gm_l16, (void *)NULL, cx, NULL, t18, t20, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t23 = (uint8_t)((((uint8_t *)&gm_l16))[24] != 0);
    if (t23) {
        memmove(((uint8_t *)&gm_l2), ((uint8_t *)&gm_l16), 24);
    } else {
        gm_t9805qtonbsag t24;
        memset(&t24, 0, sizeof t24);
        F.ret = t24;
        goto gm_fret;
    }
    {
        void * t25 = gm_l0;
        void * t26 = GM_LD(void *, (((uint8_t *)t25) + 384));
        void * t27 = GM_LD(void *, (((uint8_t *)t26) + 1048));
        uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t26) + 1048) + 8));
        uint32_t t29 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
        if ((uintptr_t)t29 >= (uintptr_t)(t28)) gm_trap_index((uintptr_t)t29, t28, gm_srcn0mgmph5u0oo, 340, 13);
        memmove(((uint8_t *)&F.l3), (((uint8_t *)t27) + (uintptr_t)t29 * 56), 56);
    }
    uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)&gm_l2) + 8) + 8));
    uint64_t t31 = GM_LD(uint64_t, ((((uint8_t *)&F.l3) + 24) + 8));
    uint8_t t32 = (!(t30 == t31));
    if (t32) {
        void * t33 = gm_l0;
        void * t34 = gm_l1;
        void * t35 = GM_LD(void *, ((uint8_t *)t34));
        gm_tl874t2atnlh3 t36 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t35) + 80));
        gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        uint64_t t38 = GM_LD(uint64_t, ((((uint8_t *)&F.l3) + 24) + 8));
        gm_t3877pk7lv748 t39;
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 0), t37);
        GM_ST(uint64_t, ((uint8_t *)&t39 + 16), t38);
        gm_b16_8 t40 = gm_f_format_ql3u2no((void *)NULL, cx, NULL, &t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&t40));
        gm_b0_1 t42 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t33, t36, t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9805qtonbsag t43;
        memset(&t43, 0, sizeof t43);
        F.ret = t43;
        goto gm_fret;
    }
    void * t44 = gm_l0;
    void * t45 = GM_LD(void *, (((uint8_t *)t44) + 384));
    uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t45) + 504) + 8));
    if (!((uint64_t)(t46) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcn0mgmph5u0oo, 345, 12);
    uint32_t t47 = (uint32_t)t46;
    gm_l4 = t47;
    {
        void * t48 = gm_l0;
        void * t49 = GM_LD(void *, (((uint8_t *)t48) + 384));
        void * t50 = (void *)(((uint8_t *)t49) + 504);
        gm_tiilmfd16v3fc t51 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l2));
        gm_b16_8 t52 = gm_f_empty_slice_d914i5u();
        gm_t1cs2fjnrqap1 t53;
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t53 + 0), t51);
        GM_ST(gm_b16_8, ((uint8_t *)&t53 + 24), t52);
        gm_b0_1 t54 = gm_f_push_bu0mlkm((void *)NULL, cx, NULL, t50, &t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t55 = gm_l1;
    gm_b16_8 t56 = GM_LD(gm_b16_8, (((uint8_t *)t55) + 8));
    gm_l5 = t56;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t57 = gm_l6;
            uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t59 = (t57 < t58);
            if (!t59) {
                goto gm_lb1;
            }
            {
                void * t60 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t62 = gm_l6;
                {
                    {
                        memmove(((uint8_t *)&F.l7), (((uint8_t *)t60) + (uintptr_t)t62 * 72), 72);
                        gm_l8 = ((uint8_t)0);
                        gm_b16_8 t63 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 40));
                        gm_l9 = t63;
                        gm_l10 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t64 = gm_l10;
                                uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                uint8_t t66 = (t64 < t65);
                                if (!t66) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t67 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                    uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                    uint64_t t69 = gm_l10;
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l11), (((uint8_t *)t67) + (uintptr_t)t69 * 56), 56);
                                            gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                                            gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                                            uint8_t t72 = (gm_eq0iqiubfm7e(((uint8_t *)&t70), ((uint8_t *)&t71)));
                                            if (t72) {
                                                gm_l8 = ((uint8_t)1);
                                            }
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 349, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t73 = gm_l10;
                                uint64_t r74; bool o75 = __builtin_add_overflow(t73, ((uint64_t)1ULL), &r74);
                                uint64_t t76 = r74;
                                gm_l10 = t76;
                            }
                        }
gm_lb6:;
                        uint8_t t77 = gm_l8;
                        uint8_t t78 = (uint8_t)!t77;
                        if (t78) {
                            void * t79 = gm_l0;
                            gm_tl874t2atnlh3 t80 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l7) + 16));
                            gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                            gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                            gm_t6j6smj7qoctu t83;
                            GM_ST(gm_b16_8, ((uint8_t *)&t83 + 0), t81);
                            GM_ST(gm_b16_8, ((uint8_t *)&t83 + 16), t82);
                            gm_b16_8 t84 = gm_f_format_74vh99o((void *)NULL, cx, NULL, &t83);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
                            gm_b0_1 t86 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t79, t80, t85);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        gm_l12 = ((int32_t)0LL);
                        void * t87 = gm_l1;
                        gm_b16_8 t88 = GM_LD(gm_b16_8, (((uint8_t *)t87) + 8));
                        gm_l13 = t88;
                        gm_l14 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t89 = gm_l14;
                                uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint8_t t91 = (t89 < t90);
                                if (!t91) {
                                    goto gm_lb11;
                                }
                                {
                                    void * t92 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                    uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                    uint64_t t94 = gm_l14;
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l15), (((uint8_t *)t92) + (uintptr_t)t94 * 72), 72);
                                            gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
                                            gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                                            uint8_t t97 = (gm_eq0iqiubfm7e(((uint8_t *)&t95), ((uint8_t *)&t96)));
                                            if (t97) {
                                                int32_t t98 = gm_l12;
                                                int32_t r99; bool o100 = __builtin_add_overflow(t98, ((int32_t)1LL), &r99);
                                                if (o100) gm_trap("integer overflow in `+`", gm_srcn0mgmph5u0oo, 355, 45);
                                                int32_t t101 = r99;
                                                gm_l12 = t101;
                                            }
                                            goto gm_lb14;
                                        }
gm_lb15:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 354, 9);
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                uint64_t t102 = gm_l14;
                                uint64_t r103; bool o104 = __builtin_add_overflow(t102, ((uint64_t)1ULL), &r103);
                                uint64_t t105 = r103;
                                gm_l14 = t105;
                            }
                        }
gm_lb11:;
                        int32_t t106 = gm_l12;
                        uint8_t t107 = (t106 > ((int32_t)1LL));
                        if (t107) {
                            void * t108 = gm_l0;
                            gm_tl874t2atnlh3 t109 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l7) + 16));
                            gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                            gm_tnpifv20irnph t111;
                            GM_ST(gm_b16_8, ((uint8_t *)&t111 + 0), t110);
                            gm_b16_8 t112 = gm_f_format_kvhj8q4((void *)NULL, cx, NULL, t111);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t113 = GM_LD(gm_b16_8, ((uint8_t *)&t112));
                            gm_b0_1 t114 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t108, t109, t113);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 347, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t115 = gm_l6;
            uint64_t r116; bool o117 = __builtin_add_overflow(t115, ((uint64_t)1ULL), &r116);
            uint64_t t118 = r116;
            gm_l6 = t118;
        }
    }
gm_lb1:;
    uint32_t t119 = gm_l4;
    gm_t9805qtonbsag t120;
    GM_ST(uint8_t, (uint8_t *)&t120 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t120 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t120), t119);
    ((uint8_t *)&t120)[4] = 1;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_note_near_misses_hr4e2cd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_note_near_misses_hr4e2cd F;
    void * gm_l0; /* cx */
    uint64_t gm_l1; /* start */
    gm_b16_8 gm_l2; /* handled */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint8_t gm_l6; /* named */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_tiilmfd16v3fc gm_l9; /* x */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_tiilmfd16v3fc gm_l12; /* x */
    GM_STACK_CHECK(&F, 551u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, (((uint8_t *)t17) + 64));
    uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t17) + 64) + 8));
    uint64_t t20 = gm_l1;
    uint64_t t21 = (uintptr_t)t20;
    uint64_t t22 = (uintptr_t)t19;
    if (t21 > t22 || t22 > (uintptr_t)t19) gm_trap_slice(t21, t22, t19, gm_srcn0mgmph5u0oo, 239, 14);
    uint64_t t23 = ((uintptr_t)t19) - (uintptr_t)t20;
    gm_b16_8 t24;
    GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t18 + (uintptr_t)t20 * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
    gm_l3 = t24;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t25 = gm_l4;
            uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t27 = (t25 < t26);
            if (!t27) {
                goto gm_lb1;
            }
            {
                void * t28 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t30 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t28) + (uintptr_t)t30 * 40), 40);
                        gm_l6 = ((uint8_t)0);
                        gm_b16_8 t31 = gm_l2;
                        gm_l7 = t31;
                        gm_l8 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t32 = gm_l8;
                                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                uint8_t t34 = (t32 < t33);
                                if (!t34) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t35 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                    uint64_t t37 = gm_l8;
                                    {
                                        {
                                            memmove(((uint8_t *)&gm_l9), (((uint8_t *)t35) + (uintptr_t)t37 * 24), 24);
                                            void * t38 = (void *)((uint8_t *)&gm_l9);
                                            void * t39 = (void *)((uint8_t *)&F.l5);
                                            int32_t t40 = gm_f_cmp_ref_8ntrqll(t38, t39);
                                            uint8_t t41 = ((t40 == ((int32_t)0LL)));
                                            if (t41) {
                                                gm_l6 = ((uint8_t)1);
                                            }
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 241, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t42 = gm_l8;
                                uint64_t r43; bool o44 = __builtin_add_overflow(t42, ((uint64_t)1ULL), &r43);
                                uint64_t t45 = r43;
                                gm_l8 = t45;
                            }
                        }
gm_lb6:;
                        uint8_t t46 = gm_l6;
                        if (t46) {
                            goto gm_lb3;
                        }
                        gm_b16_8 t47 = gm_l2;
                        gm_l10 = t47;
                        gm_l11 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t48 = gm_l11;
                                uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint8_t t50 = (t48 < t49);
                                if (!t50) {
                                    goto gm_lb11;
                                }
                                {
                                    void * t51 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                    uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                    uint64_t t53 = gm_l11;
                                    {
                                        {
                                            memmove(((uint8_t *)&gm_l12), (((uint8_t *)t51) + (uintptr_t)t53 * 24), 24);
                                            uint32_t t54 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
                                            uint32_t t55 = GM_LD(uint32_t, ((uint8_t *)&F.l5));
                                            uint8_t t56 = ((t54 == t55));
                                            if (t56) {
                                                {
                                                    void * t57 = gm_l0;
                                                    void * t58 = (void *)(((uint8_t *)t57) + 1240);
                                                    gm_tl874t2atnlh3 t59 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l5) + 24));
                                                    gm_tiilmfd16v3fc t60 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l12));
                                                    gm_tj44oivvogvtl t61;
                                                    GM_ST(uint32_t, (uint8_t *)&t61 + 36, 0);
                                                    GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t61 + 0), t60);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t61 + 24), t59);
                                                    gm_b0_1 t62 = gm_f_push_3onuaru((void *)NULL, cx, NULL, t58, &t61);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb11;
                                            }
                                            goto gm_lb14;
                                        }
gm_lb15:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 245, 9);
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                uint64_t t63 = gm_l11;
                                uint64_t r64; bool o65 = __builtin_add_overflow(t63, ((uint64_t)1ULL), &r64);
                                uint64_t t66 = r64;
                                gm_l11 = t66;
                            }
                        }
gm_lb11:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 239, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t67 = gm_l4;
            uint64_t r68; bool o69 = __builtin_add_overflow(t67, ((uint64_t)1ULL), &r68);
            uint64_t t70 = r68;
            gm_l4 = t70;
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
inline __attribute__((aligned(4))) void * gm_f_pending_handler_literal_3hqdgg4(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_pending_handler_literal_3hqdgg4 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* lit */
    gm_tl874t2atnlh3 gm_l2; /* span */
    uint32_t gm_l3; /* hid */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    GM_STACK_CHECK(&F, 666u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l8;
    void * t7 = gm_l0;
    void * t8 = gm_l1;
    gm_t9805qtonbsag t9 = gm_f_new_handler_literal_bv98g00((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t9;
    uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
    if (t10) {
        uint32_t t11 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
        gm_l3 = t11;
    } else {
        void * t12 = gm_l0;
        void * t13 = GM_LD(void *, (((uint8_t *)t12) + 384));
        gm_tl874t2atnlh3 t14 = gm_l2;
        void * t15 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t13, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t15;
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_5dhgg4i((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t16;
    }
    void * t17 = gm_l0;
    gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)t17) + 400));
    gm_l5 = t18;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t19 = gm_l6;
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                void * t22 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t24 = gm_l6;
                {
                    {
                        memmove(((uint8_t *)&F.l7), (((uint8_t *)t22) + (uintptr_t)t24 * 40), 40);
                        void * t25 = (void *)((uint8_t *)&F.l4);
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
                        gm_b0_1 t27 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t25, t26);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 389, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t28 = gm_l6;
            uint64_t r29; bool o30 = __builtin_add_overflow(t28, ((uint64_t)1ULL), &r29);
            uint64_t t31 = r29;
            gm_l6 = t31;
        }
    }
gm_lb1:;
    {
        void * t32 = gm_l0;
        void * t33 = (void *)(((uint8_t *)t32) + 1160);
        uint32_t t34 = gm_l3;
        void * t35 = gm_l1;
        gm_tl874t2atnlh3 t36 = gm_l2;
        void * t37 = gm_l0;
        uint64_t t38 = GM_LD(uint64_t, ((((uint8_t *)t37) + 840) + 8));
        gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        void * t40 = gm_l0;
        void * t41 = GM_LD(void *, (((uint8_t *)t40) + 384));
        uint64_t t42 = GM_LD(uint64_t, ((((uint8_t *)t41) + 1728) + 8));
        void * t43 = gm_l0;
        uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)t43) + 104) + 8));
        void * t45 = gm_l0;
        uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t45) + 304) + 8));
        gm_tkhl5gcodu1a6 t47;
        GM_ST(uint32_t, (uint8_t *)&t47 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t47 + 28, 0);
        GM_ST(uint32_t, ((uint8_t *)&t47 + 0), t34);
        GM_ST(void *, ((uint8_t *)&t47 + 8), t35);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t47 + 16), t36);
        GM_ST(uint64_t, ((uint8_t *)&t47 + 32), t38);
        GM_ST(gm_b16_8, ((uint8_t *)&t47 + 40), t39);
        GM_ST(uint64_t, ((uint8_t *)&t47 + 56), t42);
        GM_ST(uint64_t, ((uint8_t *)&t47 + 64), t44);
        GM_ST(uint64_t, ((uint8_t *)&t47 + 72), t46);
        gm_b0_1 t48 = gm_f_push_gi2g734((void *)NULL, cx, NULL, t33, &t47);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t49 = gm_l0;
        void * t50 = GM_LD(void *, (((uint8_t *)t49) + 384));
        void * t51 = (void *)(((uint8_t *)t50) + 8);
        uint32_t t52 = gm_l3;
        gm_t53at80pfdus3 t53;
        memset(&t53, 0, sizeof t53);
        GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)25ULL));
        GM_ST(uint32_t, ((uint8_t *)&t53 + 8), t52);
        gm_t88rcucg1b7uk t54 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t51, &t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t55 = gm_l3;
        gm_tl874t2atnlh3 t56 = gm_l2;
        gm_tmun1frmr8p8u t57;
        memset(&t57, 0, sizeof t57);
        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)27ULL));
        GM_ST(uint32_t, ((uint8_t *)&t57 + 8), t55);
        void * t58 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t54, &t57, t56);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t58;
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
__attribute__((aligned(4))) void gm_f_remove_handled_performs_uvibbqm(void * a0, uint64_t a1, uint64_t a2, gm_b16_8 a3, uint8_t a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_remove_handled_performs_uvibbqm F;
    void * gm_l0; /* cx */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* n */
    gm_b16_8 gm_l3; /* handled */
    uint8_t gm_l4; /* bad_handler */
    uint64_t gm_l5; /* i */
    uint8_t gm_l7; /* handles */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_tiilmfd16v3fc gm_l10; /* x */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_trevnmecc5pjt gm_l13; /* sh */
    GM_STACK_CHECK(&F, 510u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint64_t t17 = gm_l1;
    gm_l5 = t17;
    {
        for (;;) {
            uint64_t t18 = gm_l5;
            void * t19 = gm_l0;
            uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)t19) + 64) + 8));
            uint8_t t21 = (t18 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                void * t22 = gm_l0;
                void * t23 = GM_LD(void *, (((uint8_t *)t22) + 64));
                uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t22) + 64) + 8));
                uint64_t t25 = gm_l5;
                if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_srcn0mgmph5u0oo, 279, 14);
                memmove(((uint8_t *)&F.l6), (((uint8_t *)t23) + (uintptr_t)t25 * 40), 40);
                uint8_t t26 = gm_l4;
                gm_l7 = t26;
                gm_b16_8 t27 = gm_l3;
                gm_l8 = t27;
                gm_l9 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t28 = gm_l9;
                        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint8_t t30 = (t28 < t29);
                        if (!t30) {
                            goto gm_lb4;
                        }
                        {
                            void * t31 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t33 = gm_l9;
                            {
                                {
                                    memmove(((uint8_t *)&gm_l10), (((uint8_t *)t31) + (uintptr_t)t33 * 24), 24);
                                    void * t34 = (void *)((uint8_t *)&gm_l10);
                                    void * t35 = (void *)((uint8_t *)&F.l6);
                                    int32_t t36 = gm_f_cmp_ref_8ntrqll(t34, t35);
                                    uint8_t t37 = ((t36 == ((int32_t)0LL)));
                                    if (t37) {
                                        gm_l7 = ((uint8_t)1);
                                    }
                                    goto gm_lb7;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 281, 9);
                            }
gm_lb7:;
                        }
gm_lb6:;
                        uint64_t t38 = gm_l9;
                        uint64_t r39; bool o40 = __builtin_add_overflow(t38, ((uint64_t)1ULL), &r39);
                        uint64_t t41 = r39;
                        gm_l9 = t41;
                    }
                }
gm_lb4:;
                void * t42 = gm_l0;
                gm_b16_8 t43 = GM_LD(gm_b16_8, (((uint8_t *)t42) + 1200));
                gm_l11 = t43;
                gm_l12 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t44 = gm_l12;
                        uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                        uint8_t t46 = (t44 < t45);
                        if (!t46) {
                            goto gm_lb9;
                        }
                        {
                            void * t47 = GM_LD(void *, ((uint8_t *)&gm_l11));
                            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                            uint64_t t49 = gm_l12;
                            {
                                {
                                    memmove(((uint8_t *)&gm_l13), (((uint8_t *)t47) + (uintptr_t)t49 * 24), 24);
                                    {
                                        {
                                            gm_tl874t2atnlh3 t50 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l13));
                                            gm_tl874t2atnlh3 t51 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l6) + 24));
                                            uint8_t t52 = (gm_eqff85ac10o3(((uint8_t *)&t50), ((uint8_t *)&t51)));
                                            if (!t52) {
                                                goto gm_lb15;
                                            }
                                            uint64_t t53 = gm_l2;
                                            uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 16));
                                            uint8_t t55 = (t53 >= t54);
                                            if (!t55) {
                                                goto gm_lb15;
                                            }
                                            gm_l7 = ((uint8_t)0);
                                            goto gm_lb14;
                                        }
gm_lb15:;
                                    }
gm_lb14:;
                                    goto gm_lb12;
                                }
gm_lb13:;
                                gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 285, 9);
                            }
gm_lb12:;
                        }
gm_lb11:;
                        uint64_t t56 = gm_l12;
                        uint64_t r57; bool o58 = __builtin_add_overflow(t56, ((uint64_t)1ULL), &r57);
                        uint64_t t59 = r57;
                        gm_l12 = t59;
                    }
                }
gm_lb9:;
                uint8_t t60 = gm_l7;
                if (t60) {
                    void * t61 = gm_l0;
                    void * t62 = (void *)(((uint8_t *)t61) + 64);
                    uint64_t t63 = gm_l5;
                    gm_tj44oivvogvtl t64;
                    gm_f_remove_vrfdutr((void *)&t64, t62, t63);
                } else {
                    uint64_t t65 = gm_l5;
                    uint64_t r66; bool o67 = __builtin_add_overflow(t65, ((uint64_t)1ULL), &r66);
                    if (o67) gm_trap("integer overflow in `+`", gm_srcn0mgmph5u0oo, 291, 13);
                    uint64_t t68 = r66;
                    gm_l5 = t68;
                }
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_unnamed_installs_opefpek(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_report_unnamed_installs_opefpek F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* decls */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* id */
    gm_b16_8 gm_l8; /* set */
    GM_STACK_CHECK(&F, 865u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_epvducg((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t7;
    }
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
                        uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t12) + (uintptr_t)t14 * 4));
                        gm_l7 = t15;
                        void * t16 = (void *)((uint8_t *)&F.l4);
                        void * t17 = gm_l0;
                        void * t18 = GM_LD(void *, (((uint8_t *)t17) + 384));
                        void * t19 = (void *)(((uint8_t *)t18) + 8);
                        void * t20 = gm_l0;
                        void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
                        void * t22 = GM_LD(void *, (((uint8_t *)t21) + 544));
                        uint64_t t23 = GM_LD(uint64_t, ((((uint8_t *)t21) + 544) + 8));
                        uint32_t t24 = gm_l7;
                        if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_srcn0mgmph5u0oo, 209, 55);
                        uint32_t t25 = GM_LD(uint32_t, (((uint8_t *)t22) + (uintptr_t)t24 * 72));
                        gm_b16_8 t26 = gm_f_effect_name_prpp0ip(t19, t25);
                        gm_b0_1 t27 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t16, t26);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 209, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t28 = gm_l6;
            uint64_t r29; bool o30 = __builtin_add_overflow(t28, ((uint64_t)1ULL), &r29);
            uint64_t t31 = r29;
            gm_l6 = t31;
        }
    }
gm_lb1:;
    gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
    gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
    gm_b16_8 t34;
    GM_ST(void *, (uint8_t *)&t34, (void *)(gm_s0m0qaokk51g0));
    GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(3));
    gm_b16_8 t35 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t33, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t35;
    {
        gm_tl874t2atnlh3 t36 = gm_l3;
        void * t37 = gm_l0;
        gm_t88rcucg1b7uk t38 = gm_l2;
        gm_b16_8 t39 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t37, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t40 = gm_l8;
        gm_b16_8 t41 = gm_l8;
        gm_tfeab279c16rr t42;
        GM_ST(gm_b16_8, ((uint8_t *)&t42 + 0), t39);
        GM_ST(gm_b16_8, ((uint8_t *)&t42 + 16), t40);
        GM_ST(gm_b16_8, ((uint8_t *)&t42 + 32), t41);
        gm_b16_8 t43 = gm_f_format_2mhmjlj((void *)NULL, cx, NULL, &t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&t43));
        gm_t4gut2c9fj1kt t45;
        gm_f_error_s6hn871((void *)&t45, (void *)NULL, cx, NULL, t36, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t45;
    }
    void * t46 = (void *)((uint8_t *)&F.l9);
    gm_b16_8 t47 = gm_l8;
    gm_tnpifv20irnph t48;
    GM_ST(gm_b16_8, ((uint8_t *)&t48 + 0), t47);
    gm_b16_8 t49 = gm_f_format_m9jsuj4((void *)NULL, cx, NULL, t48);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&t49));
    uint32_t t51 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
    uint32_t t52 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 4));
    uint32_t t53 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 4));
    gm_tl874t2atnlh3 t54;
    GM_ST(uint32_t, ((uint8_t *)&t54 + 0), t51);
    GM_ST(uint32_t, ((uint8_t *)&t54 + 4), t52);
    GM_ST(uint32_t, ((uint8_t *)&t54 + 8), t53);
    gm_b16_8 t55 = gm_l8;
    gm_tnpifv20irnph t56;
    GM_ST(gm_b16_8, ((uint8_t *)&t56 + 0), t55);
    gm_b16_8 t57 = gm_f_format_6vl27bk((void *)NULL, cx, NULL, t56);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
    gm_b0_1 t59 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t46, t50, t54, t58);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t60 = gm_l0;
        void * t61 = GM_LD(void *, (((uint8_t *)t60) + 384));
        gm_b0_1 t62 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t61, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l9)));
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
__attribute__((aligned(4))) void * gm_f_resume_expr_l33thg3(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_resume_expr_l33thg3 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* k */
    void * gm_l2; /* value */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* v */
    gm_tcpfb8f2ne9p9 gm_l5; /* c */
    void * gm_l6; /* tys */
    void * gm_l7; /* v */
    void * gm_l8; /* x */
    void * gm_l9; /* e */
    GM_STACK_CHECK(&F, 643u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tuqc9k0g5qf5e gm_l10;
    {
        void * t8 = gm_l0;
        gm_b16_8 t9;
        GM_ST(void *, (uint8_t *)&t9, (void *)(gm_sn6sqlran7h3r));
        GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(6));
        void * t10 = gm_l1;
        gm_f_cont_operand_i35ab8d((void *)&gm_l10, (void *)NULL, cx, NULL, t8, t9, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
    if (t11) {
        gm_tcpfb8f2ne9p9 t12 = GM_LD(gm_tcpfb8f2ne9p9, ((uint8_t *)&gm_l10));
        gm_l5 = t12;
    } else {
        {
            {
                uint8_t t13 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
                if (!t13) {
                    goto gm_lb2;
                }
                void * t14 = GM_LD(void *, ((uint8_t *)&gm_l2));
                gm_l4 = t14;
                void * t15 = gm_l0;
                void * t16 = gm_l4;
                gm_tkn42u7na3t81 t17;
                memset(&t17, 0, sizeof t17);
                void * t18 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t15, t16, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 384));
        gm_tl874t2atnlh3 t21 = gm_l3;
        void * t22 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t20, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t22;
        goto gm_fret;
    }
    void * t23 = gm_l0;
    void * t24 = GM_LD(void *, (((uint8_t *)t23) + 384));
    void * t25 = (void *)(((uint8_t *)t24) + 8);
    gm_l6 = t25;
    void * t26 = gm_l0;
    void * t27 = GM_LD(void *, (((uint8_t *)t26) + 384));
    gm_tl874t2atnlh3 t28 = gm_l3;
    void * t29 = gm_f_unit_ohk62mc((void *)NULL, cx, NULL, t27, t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t29;
    {
        {
            uint8_t t30 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
            if (!t30) {
                goto gm_lb4;
            }
            void * t31 = GM_LD(void *, ((uint8_t *)&gm_l2));
            gm_l8 = t31;
            void * t32 = gm_l0;
            void * t33 = gm_l8;
            gm_t88rcucg1b7uk t34 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
            gm_tkn42u7na3t81 t35;
            GM_ST(uint8_t, (uint8_t *)&t35 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t35 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t35), t34);
            ((uint8_t *)&t35)[4] = 1;
            void * t36 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t32, t33, t35);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t36;
            void * t37 = gm_l0;
            void * t38 = gm_l9;
            gm_t88rcucg1b7uk t39 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
            void * t40 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t37, t38, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t40;
            goto gm_lb3;
        }
gm_lb4:;
        {
            {
                void * t41 = gm_l6;
                gm_t88rcucg1b7uk t42 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
                uint8_t t43 = gm_f_is_unit_n83ttnb(t41, GM_CONV(gm_csguankko4lmhd, t42));
                uint8_t t44 = (uint8_t)!t43;
                if (!t44) {
                    goto gm_lb6;
                }
                void * t45 = gm_l6;
                gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
                uint8_t t47 = gm_f_is_error_8k27gd1(t45, GM_CONV(gm_csguankko4lmhd, t46));
                uint8_t t48 = (uint8_t)!t47;
                if (!t48) {
                    goto gm_lb6;
                }
                void * t49 = gm_l0;
                gm_tl874t2atnlh3 t50 = gm_l3;
                void * t51 = gm_l0;
                gm_t88rcucg1b7uk t52 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
                gm_b16_8 t53 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t51, t52);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t54;
                GM_ST(gm_b16_8, ((uint8_t *)&t54 + 0), t53);
                gm_b16_8 t55 = gm_f_format_jlltf8b((void *)NULL, cx, NULL, t54);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
                gm_b0_1 t57 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t49, t50, t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb5;
            }
gm_lb6:;
        }
gm_lb5:;
    }
gm_lb3:;
    {
        void * t58 = gm_l6;
        gm_t88rcucg1b7uk t59 = gm_f_never_ty_b949mgo((void *)NULL, cx, NULL, t58);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t60 = GM_LD(void *, ((uint8_t *)&gm_l5));
        void * t61 = gm_l7;
        gm_t3mf58gv9kf3n t62;
        GM_ST(void *, ((uint8_t *)&t62 + 0), t60);
        GM_ST(void *, ((uint8_t *)&t62 + 8), t61);
        gm_tl874t2atnlh3 t63 = gm_l3;
        gm_tmun1frmr8p8u t64;
        memset(&t64, 0, sizeof t64);
        GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)52ULL));
        GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t64 + 8), t62);
        void * t65 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t59, &t64, t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t65;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_shield_2k6eclc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, uint64_t a2) {
    struct gm_fr_shield_2k6eclc F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* at */
    uint64_t gm_l2; /* handled */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK(&F, 266u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = ((uint64_t)0ULL);
    void * t7 = gm_l0;
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t7) + 1200) + 8));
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
                        void * t13 = gm_l0;
                        void * t14 = GM_LD(void *, (((uint8_t *)t13) + 1200));
                        uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 1200) + 8));
                        uint64_t t16 = gm_l5;
                        if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srcn0mgmph5u0oo, 459, 12);
                        gm_tl874t2atnlh3 t17 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t14) + (uintptr_t)t16 * 24));
                        gm_tl874t2atnlh3 t18 = gm_l1;
                        uint8_t t19 = (gm_eqff85ac10o3(((uint8_t *)&t17), ((uint8_t *)&t18)));
                        if (t19) {
                            void * t20 = gm_l0;
                            void * t21 = GM_LD(void *, (((uint8_t *)t20) + 1200));
                            uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t20) + 1200) + 8));
                            uint64_t t23 = gm_l5;
                            if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srcn0mgmph5u0oo, 460, 13);
                            uint64_t t24 = gm_l2;
                            GM_ST(uint64_t, ((((uint8_t *)t21) + (uintptr_t)t23 * 24) + 16), t24);
                            F.ret = GM_ZERO(gm_b0_1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 458, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t25 = gm_l4;
            uint64_t r26; bool o27 = __builtin_add_overflow(t25, ((uint64_t)1ULL), &r26);
            uint64_t t28 = r26;
            gm_l4 = t28;
        }
    }
gm_lb1:;
    void * t29 = gm_l0;
    void * t30 = (void *)(((uint8_t *)t29) + 1200);
    gm_tl874t2atnlh3 t31 = gm_l1;
    uint64_t t32 = gm_l2;
    gm_trevnmecc5pjt t33;
    GM_ST(uint32_t, (uint8_t *)&t33 + 12, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t33 + 0), t31);
    GM_ST(uint64_t, ((uint8_t *)&t33 + 16), t32);
    gm_b0_1 t34 = gm_f_push_8quniiv((void *)NULL, cx, NULL, t30, &t33);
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
__attribute__((aligned(4))) void gm_f_with_breaks_19nlbuk(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2) {
    struct gm_fr_with_breaks_19nlbuk F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* literal_ids */
    uint32_t gm_l2; /* label */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint32_t gm_l6; /* id */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_thauogv4l0dc9 gm_l9; /* b */
    uint32_t gm_l10; /* depth */
    uint64_t gm_l11; /* k */
    gm_totpdkk0mbgg9 gm_l12; /* b */
    GM_STACK_CHECK(&F, 594u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t17;
        gm_f_list_fu87ckm((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t17;
    }
    gm_b16_8 t18 = gm_l1;
    gm_l4 = t18;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t19 = gm_l5;
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                void * t22 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t24 = gm_l5;
                {
                    {
                        uint32_t t25 = GM_LD(uint32_t, (((uint8_t *)t22) + (uintptr_t)t24 * 4));
                        gm_l6 = t25;
                        void * t26 = gm_l0;
                        gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)t26) + 1040));
                        gm_l7 = t27;
                        gm_l8 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t28 = gm_l8;
                                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                uint8_t t30 = (t28 < t29);
                                if (!t30) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t31 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                    uint64_t t33 = gm_l8;
                                    {
                                        {
                                            memmove(((uint8_t *)&gm_l9), (((uint8_t *)t31) + (uintptr_t)t33 * 32), 32);
                                            uint32_t t34 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                                            uint32_t t35 = gm_l6;
                                            uint8_t t36 = ((t34 == t35));
                                            if (t36) {
                                                void * t37 = (void *)((uint8_t *)&F.l3);
                                                gm_b0_1 t38 = gm_f_push_26bmlpd((void *)NULL, cx, NULL, t37, &(*(gm_thauogv4l0dc9 *)((uint8_t *)&gm_l9)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 303, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t39 = gm_l8;
                                uint64_t r40; bool o41 = __builtin_add_overflow(t39, ((uint64_t)1ULL), &r40);
                                uint64_t t42 = r40;
                                gm_l8 = t42;
                            }
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 301, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t43 = gm_l5;
            uint64_t r44; bool o45 = __builtin_add_overflow(t43, ((uint64_t)1ULL), &r44);
            uint64_t t46 = r44;
            gm_l5 = t46;
        }
    }
gm_lb1:;
    void * t47 = gm_l0;
    uint32_t t48 = gm_f_depth_fr7pn6n(t47);
    gm_l10 = t48;
    gm_l11 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t49 = gm_l11;
            void * t50 = gm_l0;
            uint64_t t51 = GM_LD(uint64_t, ((((uint8_t *)t50) + 680) + 8));
            uint8_t t52 = (t49 < t51);
            if (!t52) {
                goto gm_lb11;
            }
            {
                void * t53 = gm_l0;
                void * t54 = GM_LD(void *, (((uint8_t *)t53) + 680));
                uint64_t t55 = GM_LD(uint64_t, ((((uint8_t *)t53) + 680) + 8));
                uint64_t t56 = gm_l11;
                if ((uintptr_t)t56 >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)t56, t55, gm_srcn0mgmph5u0oo, 310, 14);
                memmove(((uint8_t *)&gm_l12), (((uint8_t *)t54) + (uintptr_t)t56 * 32), 32);
                {
                    {
                        uint32_t t57 = GM_LD(uint32_t, (((uint8_t *)&gm_l12) + 4));
                        uint32_t t58 = gm_l2;
                        uint8_t t59 = ((t57 == t58));
                        if (!t59) {
                            goto gm_lb15;
                        }
                        uint32_t t60 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
                        uint32_t t61 = gm_l10;
                        uint8_t t62 = ((t60 == t61));
                        if (!t62) {
                            goto gm_lb15;
                        }
                        {
                            void * t63 = (void *)((uint8_t *)&F.l3);
                            gm_t88rcucg1b7uk t64 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l12) + 8));
                            gm_tl874t2atnlh3 t65 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l12) + 12));
                            void * t66 = GM_LD(void *, (((uint8_t *)&gm_l12) + 24));
                            gm_thauogv4l0dc9 t67;
                            GM_ST(uint32_t, (uint8_t *)&t67 + 20, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t67 + 0), ((uint32_t)0ULL));
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t67 + 4), t64);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t67 + 8), t65);
                            GM_ST(void *, ((uint8_t *)&t67 + 24), t66);
                            gm_b0_1 t68 = gm_f_push_26bmlpd((void *)NULL, cx, NULL, t63, &t67);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t69 = gm_l0;
                            void * t70 = (void *)(((uint8_t *)t69) + 680);
                            uint64_t t71 = gm_l11;
                            gm_totpdkk0mbgg9 t72;
                            gm_f_remove_v59hrnl((void *)&t72, t70, t71);
                        }
                        goto gm_lb14;
                    }
gm_lb15:;
                    uint64_t t73 = gm_l11;
                    uint64_t r74; bool o75 = __builtin_add_overflow(t73, ((uint64_t)1ULL), &r74);
                    if (o75) gm_trap("integer overflow in `+`", gm_srcn0mgmph5u0oo, 315, 13);
                    uint64_t t76 = r74;
                    gm_l11 = t76;
                }
gm_lb14:;
            }
gm_lb13:;
        }
    }
gm_lb11:;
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
__attribute__((aligned(4))) void * gm_f_with_expr_vi78dtj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_tkn42u7na3t81 a3) {
    struct gm_fr_with_expr_vi78dtj F;
    void * gm_l0; /* cx */
    void * gm_l1; /* w */
    uint8_t gm_l2; /* value */
    gm_tkn42u7na3t81 gm_l3; /* expect */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    gm_tkn42u7na3t81 gm_l6; /* with_expect */
    gm_t08olq97rscn3 gm_l7; /* l */
    gm_b16_8 gm_l9; /* handled */
    void * gm_l10; /* on */
    gm_th2lqbo77pvsc gm_l11; /* label_name */
    gm_t08olq97rscn3 gm_l12; /* l */
    uint32_t gm_l13; /* label */
    uint64_t gm_l14; /* start */
    uint64_t gm_l15; /* n */
    void * gm_l16; /* body */
    gm_t88rcucg1b7uk gm_l18; /* ty */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    gm_thauogv4l0dc9 gm_l21; /* b */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    gm_thauogv4l0dc9 gm_l24; /* b */
    gm_t88rcucg1b7uk gm_l25; /* bt */
    uint8_t gm_l26; /* agrees */
    void * gm_l27; /* v */
    uint8_t gm_l28; /* decl_exits */
    gm_b16_8 gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint32_t gm_l31; /* id */
    gm_t88rcucg1b7uk gm_l32; /* with_ty */
    GM_STACK_CHECK(&F, 2862u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t88rcucg1b7uk gm_l33;
    uint8_t gm_l34;
    uint8_t gm_l35;
    gm_t9qkh0rsooc8d gm_l36;
    {
        void * t38 = gm_l1;
        gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t38) + 120));
        gm_l4 = t39;
        void * t40 = gm_l0;
        void * t41 = GM_LD(void *, (((uint8_t *)t40) + 384));
        void * t42 = (void *)(((uint8_t *)t41) + 8);
        gm_l5 = t42;
        uint8_t t43 = gm_l2;
        if (t43) {
            gm_tkn42u7na3t81 t44 = gm_l3;
            gm_l6 = t44;
        } else {
            gm_tkn42u7na3t81 t45;
            memset(&t45, 0, sizeof t45);
            gm_l6 = t45;
        }
        void * t46 = gm_l0;
        gm_b0_1 t47 = gm_f_push_scope_mu7j3lg((void *)NULL, cx, NULL, t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                {
                    void * t48 = gm_l1;
                    uint8_t t49 = (uint8_t)((((uint8_t *)t48))[32] != 0);
                    if (!t49) {
                        goto gm_lb2;
                    }
                    memmove(((uint8_t *)&gm_l7), ((uint8_t *)t48), 32);
                }
                {
                    void * t50 = gm_l0;
                    gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
                    gm_tl874t2atnlh3 t52 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l7) + 16));
                    gm_ta6d02vm4prht t53;
                    memset(&t53, 0, sizeof t53);
                    GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)2ULL));
                    gm_b0_1 t54 = gm_f_declare_3l5mhoj((void *)NULL, cx, NULL, t50, t51, &t53, t52);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t55 = gm_l0;
        void * t56 = gm_l1;
        gm_tkn42u7na3t81 t57 = gm_l6;
        gm_f_with_handlers_2dg7aho((void *)&F.l8, (void *)NULL, cx, NULL, t55, t56, t57);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 40));
        gm_l9 = t58;
        void * t59 = gm_l0;
        void * t60 = gm_l1;
        gm_b16_8 t61 = gm_l9;
        gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&t61));
        void * t63 = gm_f_with_stack_9rur454((void *)NULL, cx, NULL, t59, t60, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t63;
        memset(&gm_l11, 0, sizeof gm_l11);
        {
            {
                {
                    void * t64 = gm_l1;
                    uint8_t t65 = (uint8_t)((((uint8_t *)t64))[32] != 0);
                    if (!t65) {
                        goto gm_lb4;
                    }
                    memmove(((uint8_t *)&gm_l12), ((uint8_t *)t64), 32);
                }
                {
                    gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                    GM_ST(uint8_t, (uint8_t *)&gm_l11 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l11 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l11 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l11), t66);
                    ((uint8_t *)&gm_l11)[16] = 1;
                }
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
        void * t67 = gm_l0;
        gm_tkn42u7na3t81 t68 = gm_l6;
        gm_t1qr0p6kln6tf t69;
        GM_ST(uint8_t, (uint8_t *)&t69 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t69 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)2ULL));
        GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t69 + 4), t68);
        uint32_t t70 = gm_f_new_label_3207tcb((void *)NULL, cx, NULL, t67, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l11)), ((uint8_t)0), t69);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t70;
        void * t71 = gm_l0;
        uint64_t t72 = GM_LD(uint64_t, ((((uint8_t *)t71) + 64) + 8));
        gm_l14 = t72;
        void * t73 = gm_l0;
        uint64_t t74 = GM_LD(uint64_t, ((((uint8_t *)t73) + 304) + 8));
        gm_l15 = t74;
    }
    {
        void * t75 = gm_l0;
        void * t76 = (void *)(((uint8_t *)t75) + 304);
        gm_b16_8 t77 = gm_l9;
        gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
        gm_b0_1 t79 = gm_f_extend_74ac4hb((void *)NULL, cx, NULL, t76, t78);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t80 = gm_l0;
        void * t81 = gm_l1;
        void * t82 = (void *)(((uint8_t *)t81) + 80);
        uint8_t t83 = gm_l2;
        gm_tkn42u7na3t81 t84 = gm_l3;
        void * t85 = gm_f_block_expected_bv4ukm2((void *)NULL, cx, NULL, t80, t82, t83, t84);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l16 = t85;
        void * t86 = gm_l0;
        void * t87 = (void *)(((uint8_t *)t86) + 304);
        uint64_t t88 = gm_l15;
        gm_f_truncate_k0voaim(t87, t88);
        void * t89 = gm_l0;
        void * t90 = (void *)(((uint8_t *)t89) + 104);
        gm_te5gbhu3us3k4 t91;
        gm_f_pop_ruvva9t((void *)&t91, t90);
        void * t92 = gm_l0;
        gm_f_pop_scope_g5j7o4e(t92);
        void * t93 = gm_l0;
        uint64_t t94 = gm_l14;
        gm_b16_8 t95 = gm_l9;
        gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&t95));
        gm_b0_1 t97 = gm_f_note_near_misses_hr4e2cd((void *)NULL, cx, NULL, t93, t94, t96);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t98 = gm_l0;
        uint64_t t99 = gm_l14;
        gm_b16_8 t100 = gm_l9;
        gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&t100));
        gm_b0_1 t102 = gm_f_check_handled_coincidenc_10aiigb((void *)NULL, cx, NULL, t98, t99, t101);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t103 = gm_l0;
        uint64_t t104 = gm_l14;
        uint64_t t105 = gm_l15;
        gm_b16_8 t106 = gm_l9;
        gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
        uint8_t t108 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 160));
        gm_f_remove_handled_performs_uvibbqm(t103, t104, t105, t107, t108);
        void * t109 = gm_l0;
        gm_b16_8 t110 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 80));
        gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&t110));
        uint32_t t112 = gm_l13;
        gm_f_with_breaks_19nlbuk((void *)&F.l17, (void *)NULL, cx, NULL, t109, t111, t112);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t113 = gm_l2;
        if (t113) {
            uint8_t t114 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
            if (t114) {
                gm_t88rcucg1b7uk t115 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l3));
                gm_l33 = t115;
            } else {
                void * t116 = gm_l16;
                gm_t88rcucg1b7uk t117 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t116));
                gm_l33 = t117;
            }
            gm_t88rcucg1b7uk t118 = gm_l33;
            gm_l18 = t118;
        } else {
            void * t119 = gm_l5;
            gm_t88rcucg1b7uk t120 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t119);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l18 = t120;
        }
        void * t121 = gm_l5;
        gm_t88rcucg1b7uk t122 = gm_l18;
        gm_t53at80pfdus3 t123;
        gm_f_kind_jcnt4hm((void *)&t123, t121, GM_CONV(gm_csguankko4lmhd, t122));
        uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)&t123) + 0));
        uint8_t t125 = (uint8_t)((t124 == ((uint8_t)5ULL)));
        gm_t53at80pfdus3 t126;
        memset(&t126, 0, sizeof t126);
        GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)5ULL));
        if (t125) {
            gm_b16_8 t127 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
            gm_l19 = t127;
            gm_l20 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t128 = gm_l20;
                    uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                    uint8_t t130 = (t128 < t129);
                    if (!t130) {
                        goto gm_lb5;
                    }
                    {
                        void * t131 = GM_LD(void *, ((uint8_t *)&gm_l19));
                        uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                        uint64_t t133 = gm_l20;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&gm_l21), (((uint8_t *)t131) + (uintptr_t)t133 * 32), 32);
                                }
                                {
                                    void * t134 = gm_l5;
                                    gm_t88rcucg1b7uk t135 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l21) + 4));
                                    gm_t53at80pfdus3 t136;
                                    gm_f_kind_jcnt4hm((void *)&t136, t134, GM_CONV(gm_csguankko4lmhd, t135));
                                    uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)&t136) + 0));
                                    uint8_t t138 = (uint8_t)(!(t137 == ((uint8_t)5ULL)));
                                    gm_t53at80pfdus3 t139;
                                    memset(&t139, 0, sizeof t139);
                                    GM_ST(uint8_t, ((uint8_t *)&t139 + 0), ((uint8_t)5ULL));
                                    if (t138) {
                                        gm_t88rcucg1b7uk t140 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l21) + 4));
                                        gm_l18 = t140;
                                        goto gm_lb5;
                                    }
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 33, 9);
                        }
gm_lb8:;
                    }
gm_lb7:;
                    uint64_t t141 = gm_l20;
                    uint64_t r142; bool o143 = __builtin_add_overflow(t141, ((uint64_t)1ULL), &r142);
                    uint64_t t144 = r142;
                    gm_l20 = t144;
                }
            }
gm_lb5:;
        }
    }
    {
        {
            {
                uint8_t t145 = gm_l2;
                if (!t145) {
                    goto gm_lb11;
                }
                {
                    void * t146 = gm_l5;
                    void * t147 = gm_l16;
                    gm_t88rcucg1b7uk t148 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t147));
                    gm_t53at80pfdus3 t149;
                    gm_f_kind_jcnt4hm((void *)&t149, t146, GM_CONV(gm_csguankko4lmhd, t148));
                    uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)&t149) + 0));
                    uint8_t t151 = (uint8_t)(!(t150 == ((uint8_t)5ULL)));
                    if (!t151) {
                        goto gm_lb11;
                    }
                }
                void * t152 = gm_l0;
                void * t153 = gm_l16;
                gm_t88rcucg1b7uk t154 = gm_l18;
                void * t155 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t152, t153, t154);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l16 = t155;
                goto gm_lb10;
            }
gm_lb11:;
        }
gm_lb10:;
        gm_b16_8 t156 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
        gm_l22 = t156;
        gm_l23 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t157 = gm_l23;
                uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                uint8_t t159 = (t157 < t158);
                if (!t159) {
                    goto gm_lb12;
                }
                {
                    void * t160 = GM_LD(void *, ((uint8_t *)&gm_l22));
                    uint64_t t161 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                    uint64_t t162 = gm_l23;
                    {
                        {
                            memmove(((uint8_t *)&gm_l24), (((uint8_t *)t160) + (uintptr_t)t162 * 32), 32);
                            void * t163 = gm_l0;
                            void * t164 = (void *)(((uint8_t *)t163) + 440);
                            void * t165 = gm_l0;
                            void * t166 = GM_LD(void *, (((uint8_t *)t165) + 384));
                            gm_t88rcucg1b7uk t167 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l24) + 4));
                            gm_t88rcucg1b7uk t168 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t164, t166, t167);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l25 = t168;
                            gm_t88rcucg1b7uk t169 = gm_l25;
                            gm_t88rcucg1b7uk t170 = gm_l18;
                            uint8_t t171 = (gm_eq9m6mvtmgde(((uint8_t *)&t169), ((uint8_t *)&t170)));
                            gm_l26 = t171;
                            {
                                {
                                    uint8_t t172 = gm_l26;
                                    uint8_t t173 = (uint8_t)!t172;
                                    if (!t173) {
                                        goto gm_lb18;
                                    }
                                    void * t174 = gm_l5;
                                    gm_t88rcucg1b7uk t175 = gm_l25;
                                    uint8_t t176 = gm_f_has_infer_3o82a0b(t174, GM_CONV(gm_csguankko4lmhd, t175));
                                    if (t176) {
                                        gm_l34 = ((uint8_t)1);
                                    } else {
                                        void * t177 = gm_l5;
                                        gm_t88rcucg1b7uk t178 = gm_l18;
                                        uint8_t t179 = gm_f_has_infer_3o82a0b(t177, GM_CONV(gm_csguankko4lmhd, t178));
                                        gm_l34 = t179;
                                    }
                                    uint8_t t180 = gm_l34;
                                    if (!t180) {
                                        goto gm_lb18;
                                    }
                                    void * t181 = gm_l0;
                                    void * t182 = (void *)(((uint8_t *)t181) + 440);
                                    void * t183 = gm_l5;
                                    gm_t88rcucg1b7uk t184 = gm_l25;
                                    gm_t88rcucg1b7uk t185 = gm_l18;
                                    gm_t9qkh0rsooc8d t186 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t182, t183, t184, t185);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l36 = t186;
                                    {
                                        {
                                            uint8_t t187 = (uint8_t)!((((uint8_t *)&gm_l36))[0] != 0);
                                            if (t187) {
                                                goto gm_lb20;
                                            }
                                            gm_l35 = ((uint8_t)0);
                                            goto gm_lb19;
                                        }
gm_lb20:;
                                        {
                                            gm_l35 = ((uint8_t)1);
                                            goto gm_lb19;
                                        }
gm_lb21:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 44, 79);
                                    }
gm_lb19:;
                                    uint8_t t188 = gm_l35;
                                    gm_l26 = t188;
                                    goto gm_lb17;
                                }
gm_lb18:;
                            }
gm_lb17:;
                            {
                                {
                                    uint8_t t189 = gm_l26;
                                    uint8_t t190 = (uint8_t)!t189;
                                    if (!t190) {
                                        goto gm_lb23;
                                    }
                                    void * t191 = gm_l5;
                                    gm_t88rcucg1b7uk t192 = gm_l18;
                                    uint8_t t193 = gm_f_is_error_8k27gd1(t191, GM_CONV(gm_csguankko4lmhd, t192));
                                    uint8_t t194 = (uint8_t)!t193;
                                    if (!t194) {
                                        goto gm_lb23;
                                    }
                                    {
                                        void * t195 = gm_l5;
                                        gm_t88rcucg1b7uk t196 = gm_l25;
                                        gm_t53at80pfdus3 t197;
                                        gm_f_kind_jcnt4hm((void *)&t197, t195, GM_CONV(gm_csguankko4lmhd, t196));
                                        uint8_t t198 = GM_LD(uint8_t, (((uint8_t *)&t197) + 0));
                                        uint8_t t199 = (uint8_t)(!(t198 == ((uint8_t)5ULL)));
                                        if (!t199) {
                                            goto gm_lb23;
                                        }
                                    }
                                    {
                                        {
                                            uint8_t t200 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l24) + 24)) != 0);
                                            if (!t200) {
                                                goto gm_lb25;
                                            }
                                            void * t201 = GM_LD(void *, (((uint8_t *)&gm_l24) + 24));
                                            gm_l27 = t201;
                                            void * t202 = gm_l0;
                                            void * t203 = (void *)(((uint8_t *)t202) + 440);
                                            void * t204 = gm_l0;
                                            void * t205 = GM_LD(void *, (((uint8_t *)t204) + 384));
                                            void * t206 = gm_l27;
                                            gm_t88rcucg1b7uk t207 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t206));
                                            gm_t88rcucg1b7uk t208 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t203, t205, t207);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_t88rcucg1b7uk t209 = gm_l18;
                                            uint8_t t210 = (gm_eq9m6mvtmgde(((uint8_t *)&t208), ((uint8_t *)&t209)));
                                            if (t210) {
                                                gm_l26 = ((uint8_t)1);
                                            } else {
                                                void * t211 = gm_l0;
                                                gm_t88rcucg1b7uk t212 = gm_l25;
                                                gm_t88rcucg1b7uk t213 = gm_l18;
                                                uint8_t t214 = gm_f_wraps_into_ai7p8lg((void *)NULL, cx, NULL, t211, t212, t213);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                if (t214) {
                                                    {
                                                        void * t215 = gm_l27;
                                                        void * t216 = gm_l0;
                                                        void * t217 = gm_l27;
                                                        gm_t88rcucg1b7uk t218 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t217));
                                                        void * t219 = gm_l27;
                                                        void * t220 = gm_l27;
                                                        gm_tl874t2atnlh3 t221 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t220) + 72));
                                                        void * t222 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t218, &(*(gm_tmun1frmr8p8u *)(((uint8_t *)t219) + 8)), t221);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_t88rcucg1b7uk t223 = gm_l18;
                                                        void * t224 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t216, t222, t223);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        memmove(((uint8_t *)t215), ((uint8_t *)t224), 88);
                                                    }
                                                    gm_l26 = ((uint8_t)1);
                                                }
                                            }
                                            goto gm_lb24;
                                        }
gm_lb25:;
                                    }
gm_lb24:;
                                    goto gm_lb22;
                                }
gm_lb23:;
                            }
gm_lb22:;
                            {
                                {
                                    {
                                        void * t225 = gm_l5;
                                        gm_t88rcucg1b7uk t226 = gm_l25;
                                        gm_t53at80pfdus3 t227;
                                        gm_f_kind_jcnt4hm((void *)&t227, t225, GM_CONV(gm_csguankko4lmhd, t226));
                                        uint8_t t228 = GM_LD(uint8_t, (((uint8_t *)&t227) + 0));
                                        uint8_t t229 = (uint8_t)(!(t228 == ((uint8_t)5ULL)));
                                        if (!t229) {
                                            goto gm_lb27;
                                        }
                                    }
                                    void * t230 = gm_l5;
                                    gm_t88rcucg1b7uk t231 = gm_l25;
                                    uint8_t t232 = gm_f_is_error_8k27gd1(t230, GM_CONV(gm_csguankko4lmhd, t231));
                                    uint8_t t233 = (uint8_t)!t232;
                                    if (!t233) {
                                        goto gm_lb27;
                                    }
                                    void * t234 = gm_l5;
                                    gm_t88rcucg1b7uk t235 = gm_l18;
                                    uint8_t t236 = gm_f_is_error_8k27gd1(t234, GM_CONV(gm_csguankko4lmhd, t235));
                                    uint8_t t237 = (uint8_t)!t236;
                                    if (!t237) {
                                        goto gm_lb27;
                                    }
                                    uint8_t t238 = gm_l26;
                                    uint8_t t239 = (uint8_t)!t238;
                                    if (!t239) {
                                        goto gm_lb27;
                                    }
                                    {
                                        void * t240 = gm_l0;
                                        gm_tl874t2atnlh3 t241 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l24) + 8));
                                        void * t242 = gm_l0;
                                        gm_t88rcucg1b7uk t243 = gm_l25;
                                        gm_b16_8 t244 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t242, t243);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t245 = gm_l0;
                                        gm_t88rcucg1b7uk t246 = gm_l18;
                                        gm_b16_8 t247 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t245, t246);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_t6j6smj7qoctu t248;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t248 + 0), t244);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t248 + 16), t247);
                                        gm_b16_8 t249 = gm_f_format_fskpepf((void *)NULL, cx, NULL, &t248);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t250 = GM_LD(gm_b16_8, ((uint8_t *)&t249));
                                        gm_b0_1 t251 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t240, t241, t250);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb26;
                                }
gm_lb27:;
                            }
gm_lb26:;
                            goto gm_lb15;
                        }
gm_lb16:;
                        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 41, 5);
                    }
gm_lb15:;
                }
gm_lb14:;
                uint64_t t252 = gm_l23;
                uint64_t r253; bool o254 = __builtin_add_overflow(t252, ((uint64_t)1ULL), &r253);
                uint64_t t255 = r253;
                gm_l23 = t255;
            }
        }
gm_lb12:;
    }
    {
        gm_l28 = ((uint8_t)0);
        gm_b16_8 t256 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 120));
        gm_l29 = t256;
        gm_l30 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t257 = gm_l30;
                uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                uint8_t t259 = (t257 < t258);
                if (!t259) {
                    goto gm_lb28;
                }
                {
                    void * t260 = GM_LD(void *, ((uint8_t *)&gm_l29));
                    uint64_t t261 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                    uint64_t t262 = gm_l30;
                    {
                        {
                            uint32_t t263 = GM_LD(uint32_t, (((uint8_t *)t260) + (uintptr_t)t262 * 4));
                            gm_l31 = t263;
                            void * t264 = gm_l0;
                            void * t265 = GM_LD(void *, (((uint8_t *)t264) + 384));
                            void * t266 = GM_LD(void *, (((uint8_t *)t265) + 544));
                            uint64_t t267 = GM_LD(uint64_t, ((((uint8_t *)t265) + 544) + 8));
                            uint32_t t268 = gm_l31;
                            if ((uintptr_t)t268 >= (uintptr_t)(t267)) gm_trap_index((uintptr_t)t268, t267, gm_srcn0mgmph5u0oo, 67, 12);
                            uint8_t t269 = GM_LD(uint8_t, ((((uint8_t *)t266) + (uintptr_t)t268 * 72) + 64));
                            if (t269) {
                                gm_l28 = ((uint8_t)1);
                            }
                            goto gm_lb31;
                        }
gm_lb32:;
                        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 66, 5);
                    }
gm_lb31:;
                }
gm_lb30:;
                uint64_t t270 = gm_l30;
                uint64_t r271; bool o272 = __builtin_add_overflow(t270, ((uint64_t)1ULL), &r271);
                uint64_t t273 = r271;
                gm_l30 = t273;
            }
        }
gm_lb28:;
        void * t274 = gm_l0;
        void * t275 = (void *)(((uint8_t *)t274) + 440);
        void * t276 = gm_l0;
        void * t277 = GM_LD(void *, (((uint8_t *)t276) + 384));
        gm_t88rcucg1b7uk t278 = gm_l18;
        gm_t88rcucg1b7uk t279 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t275, t277, t278);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l32 = t279;
        {
            {
                uint64_t t280 = GM_LD(uint64_t, ((((uint8_t *)&F.l8) + 120) + 8));
                uint8_t t281 = (t280 > ((uint64_t)0ULL));
                if (!t281) {
                    goto gm_lb34;
                }
                void * t282 = gm_l5;
                gm_t88rcucg1b7uk t283 = gm_l32;
                uint8_t t284 = gm_f_has_infer_3o82a0b(t282, GM_CONV(gm_csguankko4lmhd, t283));
                uint8_t t285 = (uint8_t)!t284;
                if (!t285) {
                    goto gm_lb34;
                }
                void * t286 = gm_l5;
                gm_t88rcucg1b7uk t287 = gm_l32;
                uint8_t t288 = gm_f_is_error_8k27gd1(t286, GM_CONV(gm_csguankko4lmhd, t287));
                uint8_t t289 = (uint8_t)!t288;
                if (!t289) {
                    goto gm_lb34;
                }
                void * t290 = gm_l0;
                void * t291 = GM_LD(void *, (((uint8_t *)t290) + 384));
                void * t292 = (void *)(((uint8_t *)t291) + 760);
                gm_b16_8 t293 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 120));
                gm_t88rcucg1b7uk t294 = gm_l32;
                gm_tl874t2atnlh3 t295 = gm_l4;
                gm_tekl8c9g34a9k t296;
                GM_ST(gm_b16_8, ((uint8_t *)&t296 + 0), t293);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t296 + 16), t294);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t296 + 20), t295);
                gm_b0_1 t297 = gm_f_push_v83fn9o((void *)NULL, cx, NULL, t292, &t296);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb33;
            }
gm_lb34:;
        }
gm_lb33:;
    }
    {
        {
            {
                uint8_t t298 = gm_l2;
                uint8_t t299 = (uint8_t)!t298;
                if (!t299) {
                    goto gm_lb36;
                }
                {
                    void * t300 = gm_l5;
                    void * t301 = gm_l16;
                    gm_t88rcucg1b7uk t302 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t301));
                    gm_t53at80pfdus3 t303;
                    gm_f_kind_jcnt4hm((void *)&t303, t300, GM_CONV(gm_csguankko4lmhd, t302));
                    uint8_t t304 = GM_LD(uint8_t, (((uint8_t *)&t303) + 0));
                    uint8_t t305 = (uint8_t)((t304 == ((uint8_t)5ULL)));
                    if (!t305) {
                        goto gm_lb36;
                    }
                }
                uint64_t t306 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 8));
                uint8_t t307 = ((t306 == ((uint64_t)0ULL)));
                if (!t307) {
                    goto gm_lb36;
                }
                uint8_t t308 = gm_l28;
                uint8_t t309 = (uint8_t)!t308;
                if (!t309) {
                    goto gm_lb36;
                }
                void * t310 = gm_l5;
                gm_t88rcucg1b7uk t311 = gm_f_never_ty_b949mgo((void *)NULL, cx, NULL, t310);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l18 = t311;
                goto gm_lb35;
            }
gm_lb36:;
        }
gm_lb35:;
        gm_t88rcucg1b7uk t312 = gm_l18;
        uint32_t t313 = gm_l13;
        gm_b16_8 t314 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
        void * t315 = gm_l10;
        void * t316 = gm_l16;
        gm_t710lsrq1m8gk t317;
        GM_ST(uint32_t, (uint8_t *)&t317 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t317 + 0), t313);
        GM_ST(gm_b16_8, ((uint8_t *)&t317 + 8), t314);
        GM_ST(void *, ((uint8_t *)&t317 + 24), t315);
        GM_ST(void *, ((uint8_t *)&t317 + 32), t316);
        gm_tl874t2atnlh3 t318 = gm_l4;
        gm_tmun1frmr8p8u t319;
        GM_ST(uint8_t, (uint8_t *)&t319 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t319 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t319 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t319 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t319 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t319 + 0), ((uint8_t)58ULL));
        GM_ST(gm_t710lsrq1m8gk, ((uint8_t *)&t319 + 8), t317);
        void * t320 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t312, &t319, t318);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t320;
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
__attribute__((aligned(4))) void gm_f_with_handlers_2dg7aho(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2) {
    struct gm_fr_with_handlers_2dg7aho F;
    void * gm_l0; /* cx */
    void * gm_l1; /* w */
    gm_tkn42u7na3t81 gm_l2; /* with_expect */
    void * gm_l3; /* tys */
    uint8_t gm_l8; /* bad */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* hi */
    uint64_t gm_l13; /* earlier */
    gm_teseu4tn5o422 gm_l14; /* installs */
    gm_b16_8 gm_l15; /* list_ */
    void * gm_l16; /* lit */
    void * gm_l17; /* v */
    gm_t88rcucg1b7uk gm_l18; /* t */
    uint32_t gm_l19; /* id */
    gm_tiilmfd16v3fc gm_l20; /* eref */
    gm_tnpifv20irnph gm_l21; /* set */
    gm_b16_8 gm_l22; /* decls */
    gm_tnpifv20irnph gm_l24; /* set */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint32_t gm_l27; /* id */
    gm_tiilmfd16v3fc gm_l29; /* eref */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    gm_tiilmfd16v3fc gm_l33; /* e */
    uint8_t gm_l34; /* seen */
    gm_b16_8 gm_l35; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    gm_tiilmfd16v3fc gm_l37; /* x */
    gm_tnpifv20irnph gm_l38; /* set */
    GM_STACK_CHECK(&F, 3153u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_ta74l48cll4ro gm_l39;
    void * gm_l40;
    gm_t53at80pfdus3 gm_l41;
    uint8_t gm_l42;
    uint8_t gm_l43;
    gm_t53at80pfdus3 gm_l44;
    gm_b16_8 gm_l45;
    {
        void * t39 = gm_l0;
        void * t40 = GM_LD(void *, (((uint8_t *)t39) + 384));
        void * t41 = (void *)(((uint8_t *)t40) + 8);
        gm_l3 = t41;
        gm_trqfvmjtt4sij t42;
        gm_f_list_p0pjtrh((void *)&t42, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t42;
        gm_trqfvmjtt4sij t43;
        gm_f_list_084fcd6((void *)&t43, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t43;
        gm_trqfvmjtt4sij t44;
        gm_f_list_go2qg0b((void *)&t44, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t44;
        gm_trqfvmjtt4sij t45;
        gm_f_list_go2qg0b((void *)&t45, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t45;
        gm_l8 = ((uint8_t)0);
        void * t46 = gm_l1;
        gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)t46) + 40));
        gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)&t47));
        gm_l9 = t48;
        gm_l10 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t49 = gm_l10;
                    uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                    uint8_t t51 = (t49 < t50);
                    if (!t51) {
                        goto gm_lb1;
                    }
                    {
                        {
                            uint64_t t52 = gm_l10;
                            void * t53 = GM_LD(void *, ((uint8_t *)&gm_l9));
                            uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                            uint64_t t55 = gm_l10;
                            gm_t5si4verbkncp t56 = GM_LD(gm_t5si4verbkncp, (((uint8_t *)t53) + (uintptr_t)t55 * 96));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l39 + 0), t52);
                            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&gm_l39 + 8), t56);
                            {
                                {
                                    {
                                        {
                                            uint64_t t57 = GM_LD(uint64_t, ((uint8_t *)&gm_l39));
                                            gm_l11 = t57;
                                            memmove(((uint8_t *)&F.l12), (((uint8_t *)&gm_l39) + 8), 96);
                                            uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                            gm_l13 = t58;
                                            memset(&gm_l14, 0, sizeof gm_l14);
                                            {
                                                {
                                                    uint64_t t59 = gm_l11;
                                                    void * t60 = gm_l1;
                                                    uint64_t t61 = GM_LD(uint64_t, ((((uint8_t *)t60) + 56) + 8));
                                                    uint8_t t62 = (t59 < t61);
                                                    if (!t62) {
                                                        goto gm_lb7;
                                                    }
                                                    void * t63 = gm_l1;
                                                    void * t64 = GM_LD(void *, (((uint8_t *)t63) + 56));
                                                    uint64_t t65 = GM_LD(uint64_t, ((((uint8_t *)t63) + 56) + 8));
                                                    uint64_t t66 = gm_l11;
                                                    if ((uintptr_t)t66 >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)t66, t65, gm_srcn0mgmph5u0oo, 119, 46);
                                                    uint8_t t67 = (uint8_t)(((((uint8_t *)t64) + (uintptr_t)t66 * 24))[16] != 0);
                                                    if (!t67) {
                                                        goto gm_lb7;
                                                    }
                                                    gm_b16_8 t68 = GM_LD(gm_b16_8, (((uint8_t *)t64) + (uintptr_t)t66 * 24));
                                                    gm_l15 = t68;
                                                    void * t69 = gm_l0;
                                                    void * t70 = GM_LD(void *, (((uint8_t *)t69) + 384));
                                                    void * t71 = gm_l0;
                                                    uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)t71) + 392));
                                                    gm_b16_8 t73 = gm_l15;
                                                    gm_b16_8 t74 = GM_LD(gm_b16_8, ((uint8_t *)&t73));
                                                    gm_tnpifv20irnph t75 = gm_f_resolve_effect_list_uhjlh6o((void *)NULL, cx, NULL, t70, t72, t74);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    GM_ST(uint8_t, (uint8_t *)&gm_l14 + 17, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&gm_l14 + 18, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&gm_l14 + 20, 0);
                                                    GM_ST(gm_tnpifv20irnph, ((uint8_t *)&gm_l14), t75);
                                                    ((uint8_t *)&gm_l14)[16] = 1;
                                                    goto gm_lb6;
                                                }
gm_lb7:;
                                            }
gm_lb6:;
                                            {
                                                {
                                                    void * t76 = (void *)((uint8_t *)&F.l12);
                                                    void * t77 = gm_f_handler_lit_u1lbff2(t76);
                                                    gm_l40 = t77;
                                                    uint8_t t78 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l40)) != 0);
                                                    if (!t78) {
                                                        goto gm_lb9;
                                                    }
                                                    void * t79 = GM_LD(void *, ((uint8_t *)&gm_l40));
                                                    gm_l16 = t79;
                                                    void * t80 = gm_l0;
                                                    void * t81 = gm_l16;
                                                    gm_tkn42u7na3t81 t82 = gm_l2;
                                                    gm_tl874t2atnlh3 t83 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 80));
                                                    void * t84 = gm_f_handler_literal_avosuha((void *)NULL, cx, NULL, t80, t81, t82, t83);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l17 = t84;
                                                    goto gm_lb8;
                                                }
gm_lb9:;
                                                void * t85 = gm_l0;
                                                void * t86 = (void *)((uint8_t *)&F.l12);
                                                gm_tkn42u7na3t81 t87;
                                                memset(&t87, 0, sizeof t87);
                                                void * t88 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t85, t86, t87);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l17 = t88;
                                            }
gm_lb8:;
                                            void * t89 = gm_l0;
                                            void * t90 = gm_l17;
                                            gm_t88rcucg1b7uk t91 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t90));
                                            gm_tl874t2atnlh3 t92 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 80));
                                            gm_t88rcucg1b7uk t93 = gm_f_settle_h9ikvs5((void *)NULL, cx, NULL, t89, t91, t92);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l18 = t93;
                                            void * t94 = gm_l3;
                                            gm_t88rcucg1b7uk t95 = gm_l18;
                                            gm_f_kind_jcnt4hm((void *)&gm_l41, t94, GM_CONV(gm_csguankko4lmhd, t95));
                                        }
                                        {
                                            {
                                                {
                                                    {
                                                        uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&gm_l41) + 0));
                                                        uint8_t t97 = (uint8_t)(t96 == ((uint8_t)25ULL));
                                                        if (!t97) {
                                                            goto gm_lb11;
                                                        }
                                                        uint32_t t98 = GM_LD(uint32_t, (((uint8_t *)&gm_l41) + 8));
                                                        gm_l19 = t98;
                                                        void * t99 = gm_l0;
                                                        uint64_t t100 = GM_LD(uint64_t, ((((uint8_t *)t99) + 1160) + 8));
                                                        uint8_t t101 = (t100 > ((uint64_t)0ULL));
                                                        if (t101) {
                                                            void * t102 = gm_l0;
                                                            uint32_t t103 = gm_l19;
                                                            gm_tkn42u7na3t81 t104 = gm_l2;
                                                            gm_b0_1 t105 = gm_f_check_pending_handler_l4msk6j((void *)NULL, cx, NULL, t102, t103, t104);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            void * t106 = gm_l0;
                                                            void * t107 = GM_LD(void *, (((uint8_t *)t106) + 384));
                                                            void * t108 = GM_LD(void *, (((uint8_t *)t107) + 504));
                                                            uint64_t t109 = GM_LD(uint64_t, ((((uint8_t *)t107) + 504) + 8));
                                                            uint32_t t110 = gm_l19;
                                                            if ((uintptr_t)t110 >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)t110, t109, gm_srcn0mgmph5u0oo, 127, 25);
                                                            memmove(((uint8_t *)&gm_l20), (((uint8_t *)t108) + (uintptr_t)t110 * 40), 24);
                                                        }
                                                        {
                                                            {
                                                                uint8_t t111 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
                                                                if (!t111) {
                                                                    goto gm_lb13;
                                                                }
                                                                gm_tnpifv20irnph t112 = GM_LD(gm_tnpifv20irnph, ((uint8_t *)&gm_l14));
                                                                gm_l21 = t112;
                                                                uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                                                uint8_t t114 = ((t113 == ((uint64_t)1ULL)));
                                                                if (t114) {
                                                                    void * t115 = GM_LD(void *, ((uint8_t *)&gm_l21));
                                                                    uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t116)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t116, gm_srcn0mgmph5u0oo, 128, 86);
                                                                    void * t117 = (void *)(((uint8_t *)t115) + (uintptr_t)((uint64_t)0ULL) * 24);
                                                                    void * t118 = (void *)((uint8_t *)&gm_l20);
                                                                    int32_t t119 = gm_f_cmp_ref_8ntrqll(t117, t118);
                                                                    uint8_t t120 = ((t119 == ((int32_t)0LL)));
                                                                    gm_l42 = t120;
                                                                } else {
                                                                    gm_l42 = ((uint8_t)0);
                                                                }
                                                                uint8_t t121 = gm_l42;
                                                                uint8_t t122 = (uint8_t)!t121;
                                                                if (!t122) {
                                                                    goto gm_lb13;
                                                                }
                                                                void * t123 = gm_l0;
                                                                gm_tl874t2atnlh3 t124 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 80));
                                                                void * t125 = gm_l0;
                                                                void * t126 = GM_LD(void *, (((uint8_t *)t125) + 384));
                                                                void * t127 = (void *)(((uint8_t *)t126) + 8);
                                                                uint32_t t128 = GM_LD(uint32_t, ((uint8_t *)&gm_l20));
                                                                gm_b16_8 t129 = gm_f_effect_name_prpp0ip(t127, t128);
                                                                gm_tnpifv20irnph t130;
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t130 + 0), t129);
                                                                gm_b16_8 t131 = gm_f_format_57ql46i((void *)NULL, cx, NULL, t130);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_b16_8 t132 = GM_LD(gm_b16_8, ((uint8_t *)&t131));
                                                                gm_b0_1 t133 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t123, t124, t132);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                goto gm_lb12;
                                                            }
gm_lb13:;
                                                        }
gm_lb12:;
                                                        {
                                                            void * t134 = gm_l0;
                                                            gm_b16_8 t135 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                                                            gm_b16_8 t136 = GM_LD(gm_b16_8, ((uint8_t *)&t135));
                                                            gm_tl874t2atnlh3 t137 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 80));
                                                            gm_b0_1 t138 = gm_f_check_one_handler_euhh29f((void *)NULL, cx, NULL, t134, t136, &(*(gm_tiilmfd16v3fc *)((uint8_t *)&gm_l20)), t137);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            void * t139 = (void *)((uint8_t *)&F.l5);
                                                            gm_b0_1 t140 = gm_f_push_d1r4h19((void *)NULL, cx, NULL, t139, &(*(gm_tiilmfd16v3fc *)((uint8_t *)&gm_l20)));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        void * t141 = (void *)((uint8_t *)&F.l6);
                                                        uint32_t t142 = gm_l19;
                                                        gm_b0_1 t143 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t141, t142);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        {
                                                            void * t144 = (void *)((uint8_t *)&F.l4);
                                                            void * t145 = gm_l17;
                                                            gm_t4lnf71mruqpt t146;
                                                            GM_ST(uint8_t, (uint8_t *)&t146 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t146 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t146 + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&t146 + 16, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&t146 + 24, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)0ULL));
                                                            GM_ST(void *, ((uint8_t *)&t146 + 8), t145);
                                                            gm_b0_1 t147 = gm_f_push_f5fsh94((void *)NULL, cx, NULL, t144, &t146);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        goto gm_lb10;
                                                    }
gm_lb11:;
                                                }
                                                {
                                                    {
                                                        uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)&gm_l41) + 0));
                                                        uint8_t t149 = (uint8_t)(t148 == ((uint8_t)26ULL));
                                                        if (!t149) {
                                                            goto gm_lb14;
                                                        }
                                                        gm_l8 = ((uint8_t)1);
                                                        goto gm_lb10;
                                                    }
gm_lb14:;
                                                    {
                                                        void * t150 = gm_l0;
                                                        void * t151 = GM_LD(void *, (((uint8_t *)t150) + 384));
                                                        gm_t88rcucg1b7uk t152 = gm_l18;
                                                        gm_b16_8 t153 = gm_f_handlers_of_type_5gareb4((void *)NULL, cx, NULL, t151, t152);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l22 = t153;
                                                        uint64_t t154 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                        uint8_t t155 = ((t154 == ((uint64_t)0ULL)));
                                                        if (t155) {
                                                            gm_l8 = ((uint8_t)1);
                                                            {
                                                                gm_tl874t2atnlh3 t156 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 80));
                                                                void * t157 = gm_l0;
                                                                gm_t88rcucg1b7uk t158 = gm_l18;
                                                                gm_b16_8 t159 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t157, t158);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_tnpifv20irnph t160;
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t160 + 0), t159);
                                                                gm_b16_8 t161 = gm_f_format_beqekat((void *)NULL, cx, NULL, t160);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_b16_8 t162 = GM_LD(gm_b16_8, ((uint8_t *)&t161));
                                                                gm_t4gut2c9fj1kt t163;
                                                                gm_f_error_s6hn871((void *)&t163, (void *)NULL, cx, NULL, t156, t162);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                F.l23 = t163;
                                                            }
                                                            {
                                                                {
                                                                    void * t164 = gm_l3;
                                                                    gm_t88rcucg1b7uk t165 = gm_l18;
                                                                    gm_f_kind_jcnt4hm((void *)&gm_l44, t164, GM_CONV(gm_csguankko4lmhd, t165));
                                                                    {
                                                                        {
                                                                            uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)&gm_l44) + 0));
                                                                            uint8_t t167 = (uint8_t)(t166 == ((uint8_t)8ULL));
                                                                            if (!t167) {
                                                                                goto gm_lb19;
                                                                            }
                                                                            gm_l43 = ((uint8_t)0);
                                                                            goto gm_lb18;
                                                                        }
gm_lb19:;
                                                                        {
                                                                            gm_l43 = ((uint8_t)1);
                                                                            goto gm_lb18;
                                                                        }
gm_lb20:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 142, 24);
                                                                    }
gm_lb18:;
                                                                    uint8_t t168 = gm_l43;
                                                                    if (!t168) {
                                                                        goto gm_lb17;
                                                                    }
                                                                    void * t169 = gm_l0;
                                                                    void * t170 = GM_LD(void *, (((uint8_t *)t169) + 384));
                                                                    void * t171 = gm_l3;
                                                                    gm_t88rcucg1b7uk t172 = gm_l18;
                                                                    gm_t88rcucg1b7uk t173 = gm_f_ptr_t1h2m2d((void *)NULL, cx, NULL, t171, ((uint8_t)0), t172);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_b16_8 t174 = gm_f_handlers_of_type_5gareb4((void *)NULL, cx, NULL, t170, t173);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_l45 = t174;
                                                                    uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                                                    uint8_t t176 = (t175 > ((uint64_t)0ULL));
                                                                    if (!t176) {
                                                                        goto gm_lb17;
                                                                    }
                                                                    void * t177 = (void *)((uint8_t *)&F.l23);
                                                                    void * t178 = gm_l0;
                                                                    gm_t88rcucg1b7uk t179 = gm_l18;
                                                                    gm_b16_8 t180 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t178, t179);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_tnpifv20irnph t181;
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t181 + 0), t180);
                                                                    gm_b16_8 t182 = gm_f_format_vc10pth((void *)NULL, cx, NULL, t181);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_b16_8 t183 = GM_LD(gm_b16_8, ((uint8_t *)&t182));
                                                                    gm_b0_1 t184 = gm_f_add_note_46v502s((void *)NULL, cx, NULL, t177, t183);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    goto gm_lb16;
                                                                }
gm_lb17:;
                                                            }
gm_lb16:;
                                                            {
                                                                void * t185 = gm_l0;
                                                                void * t186 = GM_LD(void *, (((uint8_t *)t185) + 384));
                                                                gm_b0_1 t187 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t186, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l23)));
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                            goto gm_lb3;
                                                        }
                                                        {
                                                            {
                                                                uint8_t t188 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
                                                                if (!t188) {
                                                                    goto gm_lb22;
                                                                }
                                                                gm_tnpifv20irnph t189 = GM_LD(gm_tnpifv20irnph, ((uint8_t *)&gm_l14));
                                                                gm_l24 = t189;
                                                                void * t190 = gm_l0;
                                                                gm_b16_8 t191 = gm_l22;
                                                                gm_tnpifv20irnph t192 = gm_l24;
                                                                gm_t88rcucg1b7uk t193 = gm_l18;
                                                                gm_tl874t2atnlh3 t194 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 80));
                                                                gm_b16_8 t195 = gm_f_installed_decls_2qshh8f((void *)NULL, cx, NULL, t190, t191, t192, t193, t194);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_l22 = t195;
                                                                goto gm_lb21;
                                                            }
gm_lb22:;
                                                            uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                            uint8_t t197 = (t196 > ((uint64_t)1ULL));
                                                            if (t197) {
                                                                void * t198 = gm_l0;
                                                                gm_b16_8 t199 = gm_l22;
                                                                gm_b16_8 t200 = GM_LD(gm_b16_8, ((uint8_t *)&t199));
                                                                gm_t88rcucg1b7uk t201 = gm_l18;
                                                                gm_tl874t2atnlh3 t202 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 80));
                                                                gm_b0_1 t203 = gm_f_report_unnamed_installs_opefpek((void *)NULL, cx, NULL, t198, t200, t201, t202);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                        }
gm_lb21:;
                                                        gm_b16_8 t204 = gm_l22;
                                                        gm_l25 = t204;
                                                        gm_l26 = ((uint64_t)0ULL);
                                                        {
                                                            for (;;) {
                                                                uint64_t t205 = gm_l26;
                                                                uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                                                uint8_t t207 = (t205 < t206);
                                                                if (!t207) {
                                                                    goto gm_lb23;
                                                                }
                                                                {
                                                                    void * t208 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                                                    uint64_t t209 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                                                    uint64_t t210 = gm_l26;
                                                                    {
                                                                        {
                                                                            uint32_t t211 = GM_LD(uint32_t, (((uint8_t *)t208) + (uintptr_t)t210 * 4));
                                                                            gm_l27 = t211;
                                                                            {
                                                                                void * t212 = gm_l0;
                                                                                void * t213 = GM_LD(void *, (((uint8_t *)t212) + 384));
                                                                                void * t214 = GM_LD(void *, (((uint8_t *)t213) + 544));
                                                                                uint64_t t215 = GM_LD(uint64_t, ((((uint8_t *)t213) + 544) + 8));
                                                                                uint32_t t216 = gm_l27;
                                                                                if ((uintptr_t)t216 >= (uintptr_t)(t215)) gm_trap_index((uintptr_t)t216, t215, gm_srcn0mgmph5u0oo, 154, 29);
                                                                                memmove(((uint8_t *)&F.l28), (((uint8_t *)t214) + (uintptr_t)t216 * 72), 72);
                                                                            }
                                                                            {
                                                                                memmove(((uint8_t *)&gm_l29), ((uint8_t *)&F.l28), 24);
                                                                            }
                                                                            {
                                                                                void * t217 = gm_l0;
                                                                                gm_b16_8 t218 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                                                                                gm_b16_8 t219 = GM_LD(gm_b16_8, ((uint8_t *)&t218));
                                                                                gm_tl874t2atnlh3 t220 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 80));
                                                                                gm_b0_1 t221 = gm_f_check_one_handler_euhh29f((void *)NULL, cx, NULL, t217, t219, &(*(gm_tiilmfd16v3fc *)((uint8_t *)&gm_l29)), t220);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                            }
                                                                            {
                                                                                void * t222 = (void *)((uint8_t *)&F.l5);
                                                                                gm_b0_1 t223 = gm_f_push_d1r4h19((void *)NULL, cx, NULL, t222, &(*(gm_tiilmfd16v3fc *)((uint8_t *)&gm_l29)));
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                            }
                                                                            {
                                                                                gm_trqfvmjtt4sij t224;
                                                                                gm_f_list_084fcd6((void *)&t224, (void *)NULL, cx, NULL);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                F.l30 = t224;
                                                                            }
                                                                            gm_b16_8 t225 = GM_LD(gm_b16_8, (((uint8_t *)&F.l28) + 32));
                                                                            gm_l31 = t225;
                                                                            gm_l32 = ((uint64_t)0ULL);
                                                                            {
                                                                                for (;;) {
                                                                                    uint64_t t226 = gm_l32;
                                                                                    uint64_t t227 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                                                                    uint8_t t228 = (t226 < t227);
                                                                                    if (!t228) {
                                                                                        goto gm_lb28;
                                                                                    }
                                                                                    {
                                                                                        void * t229 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                                                                        uint64_t t230 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                                                                        uint64_t t231 = gm_l32;
                                                                                        {
                                                                                            {
                                                                                                memmove(((uint8_t *)&gm_l33), (((uint8_t *)t229) + (uintptr_t)t231 * 24), 24);
                                                                                                uint32_t t232 = GM_LD(uint32_t, ((uint8_t *)&gm_l33));
                                                                                                uint32_t t233 = GM_LD(uint32_t, ((uint8_t *)&gm_l29));
                                                                                                uint8_t t234 = ((t232 == t233));
                                                                                                if (t234) {
                                                                                                    void * t235 = gm_l0;
                                                                                                    void * t236 = (void *)(((uint8_t *)t235) + 1120);
                                                                                                    gm_tl874t2atnlh3 t237 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 80));
                                                                                                    gm_b0_1 t238 = gm_f_push_0mk7udh((void *)NULL, cx, NULL, t236, t237);
                                                                                                    if (gm_unw.kind) {
                                                                                                        goto gm_lad;
                                                                                                    }
                                                                                                }
                                                                                                gm_l34 = ((uint8_t)0);
                                                                                                void * t239 = GM_LD(void *, ((uint8_t *)&F.l5));
                                                                                                uint64_t t240 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                                                                uint64_t t241 = gm_l13;
                                                                                                uint64_t t242 = (uintptr_t)((uint64_t)0ULL);
                                                                                                uint64_t t243 = (uintptr_t)t241;
                                                                                                if (t242 > t243 || t243 > (uintptr_t)t240) gm_trap_slice(t242, t243, t240, gm_srcn0mgmph5u0oo, 163, 34);
                                                                                                uint64_t t244 = ((uintptr_t)t241) - (uintptr_t)((uint64_t)0ULL);
                                                                                                gm_b16_8 t245;
                                                                                                GM_ST(void *, (uint8_t *)&t245, (void *)(((uint8_t *)t239 + (uintptr_t)((uint64_t)0ULL) * 24)));
                                                                                                GM_ST(uintptr_t, (uint8_t *)&t245 + 8, (uintptr_t)(t244));
                                                                                                gm_l35 = t245;
                                                                                                gm_l36 = ((uint64_t)0ULL);
                                                                                                {
                                                                                                    for (;;) {
                                                                                                        uint64_t t246 = gm_l36;
                                                                                                        uint64_t t247 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                                                                                                        uint8_t t248 = (t246 < t247);
                                                                                                        if (!t248) {
                                                                                                            goto gm_lb33;
                                                                                                        }
                                                                                                        {
                                                                                                            void * t249 = GM_LD(void *, ((uint8_t *)&gm_l35));
                                                                                                            uint64_t t250 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                                                                                                            uint64_t t251 = gm_l36;
                                                                                                            {
                                                                                                                {
                                                                                                                    memmove(((uint8_t *)&gm_l37), (((uint8_t *)t249) + (uintptr_t)t251 * 24), 24);
                                                                                                                    void * t252 = (void *)((uint8_t *)&gm_l37);
                                                                                                                    void * t253 = (void *)((uint8_t *)&gm_l33);
                                                                                                                    int32_t t254 = gm_f_cmp_ref_8ntrqll(t252, t253);
                                                                                                                    uint8_t t255 = ((t254 == ((int32_t)0LL)));
                                                                                                                    if (t255) {
                                                                                                                        gm_l34 = ((uint8_t)1);
                                                                                                                    }
                                                                                                                    goto gm_lb36;
                                                                                                                }
gm_lb37:;
                                                                                                                gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 163, 25);
                                                                                                            }
gm_lb36:;
                                                                                                        }
gm_lb35:;
                                                                                                        uint64_t t256 = gm_l36;
                                                                                                        uint64_t r257; bool o258 = __builtin_add_overflow(t256, ((uint64_t)1ULL), &r257);
                                                                                                        uint64_t t259 = r257;
                                                                                                        gm_l36 = t259;
                                                                                                    }
                                                                                                }
gm_lb33:;
                                                                                                uint8_t t260 = gm_l34;
                                                                                                uint8_t t261 = (uint8_t)!t260;
                                                                                                if (t261) {
                                                                                                    void * t262 = (void *)((uint8_t *)&F.l30);
                                                                                                    gm_b0_1 t263 = gm_f_push_d1r4h19((void *)NULL, cx, NULL, t262, &(*(gm_tiilmfd16v3fc *)((uint8_t *)&gm_l33)));
                                                                                                    if (gm_unw.kind) {
                                                                                                        goto gm_lad;
                                                                                                    }
                                                                                                }
                                                                                                goto gm_lb31;
                                                                                            }
gm_lb32:;
                                                                                            gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 160, 21);
                                                                                        }
gm_lb31:;
                                                                                    }
gm_lb30:;
                                                                                    uint64_t t264 = gm_l32;
                                                                                    uint64_t r265; bool o266 = __builtin_add_overflow(t264, ((uint64_t)1ULL), &r265);
                                                                                    uint64_t t267 = r265;
                                                                                    gm_l32 = t267;
                                                                                }
                                                                            }
gm_lb28:;
                                                                            gm_b16_8 t268 = GM_LD(gm_b16_8, ((uint8_t *)&F.l30));
                                                                            gm_b16_8 t269 = GM_LD(gm_b16_8, ((uint8_t *)&t268));
                                                                            gm_tnpifv20irnph t270 = gm_f_effect_set_vtcpipr((void *)NULL, cx, NULL, t269);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_l38 = t270;
                                                                            void * t271 = gm_l0;
                                                                            void * t272 = (void *)((uint8_t *)&gm_l38);
                                                                            gm_tl874t2atnlh3 t273 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 80));
                                                                            gm_b0_1 t274 = gm_f_record_effects_0eel5vu((void *)NULL, cx, NULL, t271, t272, t273);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            void * t275 = (void *)((uint8_t *)&F.l7);
                                                                            uint32_t t276 = gm_l27;
                                                                            gm_b0_1 t277 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t275, t276);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            goto gm_lb26;
                                                                        }
gm_lb27:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 153, 17);
                                                                    }
gm_lb26:;
                                                                }
gm_lb25:;
                                                                uint64_t t278 = gm_l26;
                                                                uint64_t r279; bool o280 = __builtin_add_overflow(t278, ((uint64_t)1ULL), &r279);
                                                                uint64_t t281 = r279;
                                                                gm_l26 = t281;
                                                            }
                                                        }
gm_lb23:;
                                                        {
                                                            void * t282 = (void *)((uint8_t *)&F.l4);
                                                            gm_b16_8 t283 = gm_l22;
                                                            void * t284 = gm_l17;
                                                            gm_tpe1hv3fekn05 t285;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t285 + 0), t283);
                                                            GM_ST(void *, ((uint8_t *)&t285 + 16), t284);
                                                            gm_t4lnf71mruqpt t286;
                                                            GM_ST(uint8_t, (uint8_t *)&t286 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t286 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t286 + 4, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t286 + 0), ((uint8_t)1ULL));
                                                            GM_ST(gm_tpe1hv3fekn05, ((uint8_t *)&t286 + 8), t285);
                                                            gm_b0_1 t287 = gm_f_push_f5fsh94((void *)NULL, cx, NULL, t282, &t286);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        goto gm_lb10;
                                                    }
gm_lb15:;
                                                }
                                                {
                                                    gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 124, 9);
                                                }
                                            }
gm_lb10:;
                                        }
                                        {
                                            goto gm_lb4;
                                        }
                                    }
gm_lb5:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 113, 5);
                                }
                            }
gm_lb4:;
                        }
                    }
gm_lb3:;
                }
                {
                    uint64_t t288 = gm_l10;
                    uint64_t r289; bool o290 = __builtin_add_overflow(t288, ((uint64_t)1ULL), &r289);
                    uint64_t t291 = r289;
                    gm_l10 = t291;
                }
            }
        }
gm_lb1:;
    }
    {
        uint8_t t292 = gm_l8;
        gm_trqfvmjtt4sij t293 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l4));
        gm_trqfvmjtt4sij t294 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
        gm_trqfvmjtt4sij t295 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l6));
        gm_trqfvmjtt4sij t296 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l7));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tieqmg4s05m8e *)gm_out) + 161, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tieqmg4s05m8e *)gm_out) + 162, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tieqmg4s05m8e *)gm_out) + 164, 0);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tieqmg4s05m8e *)gm_out) + 0), t293);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tieqmg4s05m8e *)gm_out) + 40), t294);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tieqmg4s05m8e *)gm_out) + 80), t295);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tieqmg4s05m8e *)gm_out) + 120), t296);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tieqmg4s05m8e *)gm_out) + 160), t292);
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
__attribute__((aligned(4))) void * gm_f_with_stack_9rur454(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_with_stack_9rur454 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* w */
    gm_b16_8 gm_l2; /* handled */
    void * gm_l3; /* tys */
    uint8_t gm_l4; /* has_ctl */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_tiilmfd16v3fc gm_l7; /* e */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    void * gm_l11; /* st */
    gm_t88rcucg1b7uk gm_l12; /* stack_ty */
    void * gm_l13; /* v */
    GM_STACK_CHECK(&F, 555u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, (((uint8_t *)t14) + 384));
    void * t16 = (void *)(((uint8_t *)t15) + 8);
    gm_l3 = t16;
    gm_l4 = ((uint8_t)0);
    gm_b16_8 t17 = gm_l2;
    gm_l5 = t17;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l6;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t23 = gm_l6;
                {
                    {
                        memmove(((uint8_t *)&gm_l7), (((uint8_t *)t21) + (uintptr_t)t23 * 24), 24);
                        void * t24 = gm_l0;
                        void * t25 = GM_LD(void *, (((uint8_t *)t24) + 384));
                        void * t26 = GM_LD(void *, (((uint8_t *)t25) + 1048));
                        uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)t25) + 1048) + 8));
                        uint32_t t28 = GM_LD(uint32_t, ((uint8_t *)&gm_l7));
                        if ((uintptr_t)t28 >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)t28, t27, gm_srcn0mgmph5u0oo, 222, 18);
                        gm_b16_8 t29 = GM_LD(gm_b16_8, ((((uint8_t *)t26) + (uintptr_t)t28 * 56) + 40));
                        gm_l8 = t29;
                        gm_l9 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t30 = gm_l9;
                                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint8_t t32 = (t30 < t31);
                                if (!t32) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t33 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t35 = gm_l9;
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l10), (((uint8_t *)t33) + (uintptr_t)t35 * 56), 56);
                                            gm_t9qkh0rsooc8d t36 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l10) + 16));
                                            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&t36) + 0));
                                            uint8_t t38 = (uint8_t)((t37 == ((uint8_t)2ULL)));
                                            gm_t9qkh0rsooc8d t39;
                                            GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)2ULL));
                                            if (t38) {
                                                gm_l4 = ((uint8_t)1);
                                            }
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 222, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t40 = gm_l9;
                                uint64_t r41; bool o42 = __builtin_add_overflow(t40, ((uint64_t)1ULL), &r41);
                                uint64_t t43 = r41;
                                gm_l9 = t43;
                            }
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 221, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t44 = gm_l6;
            uint64_t r45; bool o46 = __builtin_add_overflow(t44, ((uint64_t)1ULL), &r45);
            uint64_t t47 = r45;
            gm_l6 = t47;
        }
    }
gm_lb1:;
    {
        {
            void * t48 = gm_l1;
            uint8_t t49 = (uint8_t)(GM_LD(void *, (((uint8_t *)t48) + 72)) != 0);
            if (!t49) {
                goto gm_lb12;
            }
            void * t50 = GM_LD(void *, (((uint8_t *)t48) + 72));
            gm_l11 = t50;
            uint8_t t51 = gm_l4;
            uint8_t t52 = (uint8_t)!t51;
            if (t52) {
                void * t53 = gm_l0;
                void * t54 = gm_l11;
                gm_tl874t2atnlh3 t55 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t54) + 80));
                gm_b16_8 t56;
                GM_ST(void *, (uint8_t *)&t56, (void *)(gm_sbn0999b7p1ph));
                GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(82));
                gm_b0_1 t57 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t53, t55, t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t58 = gm_l3;
            void * t59 = gm_l3;
            gm_t88rcucg1b7uk t60 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t59, ((uint8_t)0), ((uint16_t)8ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t88rcucg1b7uk t61 = gm_f_slice_5dt9121((void *)NULL, cx, NULL, t58, ((uint8_t)0), t60);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l12 = t61;
            void * t62 = gm_l0;
            void * t63 = gm_l11;
            gm_t88rcucg1b7uk t64 = gm_l12;
            gm_tkn42u7na3t81 t65;
            GM_ST(uint8_t, (uint8_t *)&t65 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t65 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t65), t64);
            ((uint8_t *)&t65)[4] = 1;
            void * t66 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t62, t63, t65);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t66;
            void * t67 = gm_l0;
            void * t68 = gm_l13;
            gm_t88rcucg1b7uk t69 = gm_l12;
            void * t70 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t67, t68, t69);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t70;
            goto gm_fret;
        }
gm_lb12:;
    }
gm_lb11:;
    uint8_t t71 = gm_l4;
    if (t71) {
        void * t72 = gm_l0;
        void * t73 = gm_l1;
        gm_tl874t2atnlh3 t74 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t73) + 120));
        gm_b16_8 t75;
        GM_ST(void *, (uint8_t *)&t75, (void *)(gm_s82i64ms8kog2));
        GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(93));
        gm_b0_1 t76 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t72, t74, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    F.ret = ((void *)0);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_wraps_into_ai7p8lg(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_wraps_into_ai7p8lg F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* src */
    gm_t88rcucg1b7uk gm_l2; /* target */
    void * gm_l3; /* tys */
    gm_t88rcucg1b7uk gm_l4; /* t */
    gm_t88rcucg1b7uk gm_l5; /* ok */
    gm_t88rcucg1b7uk gm_l6; /* inner */
    GM_STACK_CHECK(&F, 298u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t53at80pfdus3 gm_l7;
    uint8_t gm_l8;
    gm_t53at80pfdus3 gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    gm_t9qkh0rsooc8d gm_l12;
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, (((uint8_t *)t13) + 384));
    void * t15 = (void *)(((uint8_t *)t14) + 8);
    gm_l3 = t15;
    {
        void * t16 = gm_l3;
        gm_t88rcucg1b7uk t17 = gm_l2;
        gm_f_kind_jcnt4hm((void *)&gm_l7, t16, GM_CONV(gm_csguankko4lmhd, t17));
    }
    {
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)13ULL));
            if (!t19) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
            gm_l4 = t20;
            gm_t88rcucg1b7uk t21 = gm_l4;
            gm_l6 = t21;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)14ULL));
            if (!t23) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l7) + 8) + 4));
            gm_l5 = t24;
            gm_t88rcucg1b7uk t25 = gm_l5;
            gm_l6 = t25;
            goto gm_lb1;
        }
gm_lb3:;
        {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 83, 14);
    }
gm_lb1:;
    {
        void * t26 = gm_l3;
        gm_t88rcucg1b7uk t27 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l9, t26, GM_CONV(gm_csguankko4lmhd, t27));
    }
    {
        {
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)13ULL));
            if (!t29) {
                goto gm_lb6;
            }
            gm_l8 = ((uint8_t)1);
            goto gm_lb5;
        }
gm_lb6:;
        {
            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)14ULL));
            if (!t31) {
                goto gm_lb7;
            }
            gm_l8 = ((uint8_t)1);
            goto gm_lb5;
        }
gm_lb7:;
        {
            gm_l8 = ((uint8_t)0);
            goto gm_lb5;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 88, 8);
    }
gm_lb5:;
    uint8_t t32 = gm_l8;
    if (t32) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_t88rcucg1b7uk t33 = gm_l1;
    gm_t88rcucg1b7uk t34 = gm_l6;
    uint8_t t35 = (gm_eq9m6mvtmgde(((uint8_t *)&t33), ((uint8_t *)&t34)));
    if (t35) {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    void * t36 = gm_l3;
    gm_t88rcucg1b7uk t37 = gm_l1;
    uint8_t t38 = gm_f_has_infer_3o82a0b(t36, GM_CONV(gm_csguankko4lmhd, t37));
    if (t38) {
        gm_l10 = ((uint8_t)1);
    } else {
        void * t39 = gm_l3;
        gm_t88rcucg1b7uk t40 = gm_l6;
        uint8_t t41 = gm_f_has_infer_3o82a0b(t39, GM_CONV(gm_csguankko4lmhd, t40));
        gm_l10 = t41;
    }
    uint8_t t42 = gm_l10;
    if (t42) {
        void * t43 = gm_l0;
        void * t44 = (void *)(((uint8_t *)t43) + 440);
        void * t45 = gm_l3;
        gm_t88rcucg1b7uk t46 = gm_l1;
        gm_t88rcucg1b7uk t47 = gm_l6;
        gm_t9qkh0rsooc8d t48 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t44, t45, t46, t47);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l12 = t48;
        {
            {
                uint8_t t49 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
                if (t49) {
                    goto gm_lb10;
                }
                gm_l11 = ((uint8_t)0);
                goto gm_lb9;
            }
gm_lb10:;
            {
                gm_l11 = ((uint8_t)1);
                goto gm_lb9;
            }
gm_lb11:;
            gm_trap("no match arm matched the scrutinee", gm_srcn0mgmph5u0oo, 90, 60);
        }
gm_lb9:;
        uint8_t t50 = gm_l11;
        F.ret = t50;
        goto gm_fret;
    }
    F.ret = ((uint8_t)0);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
