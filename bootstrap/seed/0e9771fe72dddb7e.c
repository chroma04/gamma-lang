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
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
_Static_assert(sizeof(gm_cs3cuou245tr5f) == 3 && _Alignof(gm_cs3cuou245tr5f) == 1 && offsetof(gm_cs3cuou245tr5f, f0) == 0 && offsetof(gm_cs3cuou245tr5f, f1) == 1 && offsetof(gm_cs3cuou245tr5f, f2) == 2, "layout of `Restr`");
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tl874t2atnlh3 v1; } f1; } gm_t0u0j6voh3loe;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t f1; } gm_taari1s0m51a7;
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tbgd14esf0jvi;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { void * f0; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tiacef8jroje2;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
typedef struct { gm_b16_8 f0; void * f1; void * f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_tndsf0a4f4lj0;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v1; } f1; } gm_tt7ek1a8bopcl;
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; gm_t9qkh0rsooc8d f3; uint8_t p4[7]; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tv2uf4leil5hq;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0u0j6voh3loe) == 16 && _Alignof(gm_t0u0j6voh3loe) == 4 && offsetof(gm_t0u0j6voh3loe, f0) == 0 && offsetof(gm_t0u0j6voh3loe, f1) == 4, "layout of `Abort!Span`");
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_t9qkh0rsooc8d v1; void * v2; void * v3; gm_tibupt4dmcqai v4; gm_b16_8 v5; gm_b16_8 v6; gm_t9qkh0rsooc8d v7; } f1; } gm_t3fcbuehh3bs2;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v1; } f1; } gm_t4jn8fl3lmk5k;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tv2uf4leil5hq v1; } f1; } gm_ta8qa3lgiolvh;
_Static_assert(sizeof(gm_taari1s0m51a7) == 2 && _Alignof(gm_taari1s0m51a7) == 1 && offsetof(gm_taari1s0m51a7, f0) == 0 && offsetof(gm_taari1s0m51a7, f1) == 1, "layout of `?Punct`");
typedef struct { void * f0; gm_th2lqbo77pvsc f1; } gm_tagc77imt2chm;
typedef struct { gm_b16_8 f0; gm_tv2uf4leil5hq f1; } gm_taiafe1jasg4m;
typedef struct { gm_tndsf0a4f4lj0 f0; uint8_t f1; uint8_t pe[7]; } gm_taotsjen1vpbb;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t79rbdv4rafe5 v0; void * v1; } f1; } gm_tapdr2ag17fh7;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
typedef struct { gm_t08olq97rscn3 f0; gm_t79rbdv4rafe5 f1; } gm_tcuumjkg5eni6;
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_th2lqbo77pvsc v1; } f1; } gm_thk954m1ol1ig;
_Static_assert(sizeof(gm_tiacef8jroje2) == 40 && _Alignof(gm_tiacef8jroje2) == 8 && offsetof(gm_tiacef8jroje2, f0) == 0 && offsetof(gm_tiacef8jroje2, f1) == 8 && offsetof(gm_tiacef8jroje2, f2) == 24, "layout of `MatchExpr`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tndsf0a4f4lj0 v1; } f1; } gm_tjqj6atpbrqje;
typedef struct { uint8_t f0; union { gm_ts6oqppjh0ba3 v0; } f1; } gm_tjsp7bhdn2e8j;
typedef struct { gm_b16_8 f0; gm_trqfvmjtt4sij f1; } gm_tl7hpf5nlilqq;
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
_Static_assert(sizeof(gm_tndsf0a4f4lj0) == 48 && _Alignof(gm_tndsf0a4f4lj0) == 8 && offsetof(gm_tndsf0a4f4lj0, f0) == 0 && offsetof(gm_tndsf0a4f4lj0, f1) == 16 && offsetof(gm_tndsf0a4f4lj0, f2) == 24 && offsetof(gm_tndsf0a4f4lj0, f3) == 32, "layout of `Arm`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t79rbdv4rafe5 v1; } f1; } gm_toc4mrkn2e7o9;
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_t08olq97rscn3 f0; void * f1; } gm_ts686ckv8ehm2;
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tt7ek1a8bopcl) == 24 && _Alignof(gm_tt7ek1a8bopcl) == 8 && offsetof(gm_tt7ek1a8bopcl, f0) == 0 && offsetof(gm_tt7ek1a8bopcl, f1) == 8, "layout of `Abort![]Attribute`");
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
_Static_assert(sizeof(gm_tv2uf4leil5hq) == 64 && _Alignof(gm_tv2uf4leil5hq) == 8 && offsetof(gm_tv2uf4leil5hq, f0) == 0 && offsetof(gm_tv2uf4leil5hq, f1) == 8 && offsetof(gm_tv2uf4leil5hq, f2) == 24 && offsetof(gm_tv2uf4leil5hq, f3) == 32 && offsetof(gm_tv2uf4leil5hq, f4) == 40 && offsetof(gm_tv2uf4leil5hq, f5) == 48, "layout of `Binding`");
typedef struct { gm_t1s75i08qtptd f0; gm_b16_8 f1; void * f2; gm_t79rbdv4rafe5 f3; gm_tl874t2atnlh3 f4; uint8_t pe[4]; } gm_t0l6vh8eupt26;
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t3fcbuehh3bs2) == 32 && _Alignof(gm_t3fcbuehh3bs2) == 8 && offsetof(gm_t3fcbuehh3bs2, f0) == 0 && offsetof(gm_t3fcbuehh3bs2, f1) == 8, "layout of `TokenKind`");
typedef struct { gm_t3fcbuehh3bs2 f0; gm_t3fcbuehh3bs2 f1; gm_t3fcbuehh3bs2 f2; } gm_t41cj6gvba3r8;
typedef struct { gm_t1s75i08qtptd f0; gm_t08olq97rscn3 f1; gm_t79rbdv4rafe5 f2; } gm_t43d6nbdfap6p;
typedef struct { gm_b16_8 f0; gm_tjsp7bhdn2e8j f1; uint8_t p2[5]; void * f2; } gm_t4d1qrgh0vnq1;
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_t4jn8fl3lmk5k) == 40 && _Alignof(gm_t4jn8fl3lmk5k) == 8 && offsetof(gm_t4jn8fl3lmk5k, f0) == 0 && offsetof(gm_t4jn8fl3lmk5k, f1) == 8, "layout of `Abort!Ident`");
typedef struct { gm_tjsp7bhdn2e8j f0; uint8_t f1; } gm_t6k157sild47t;
typedef struct { gm_t1s75i08qtptd f0; gm_b16_8 f1; gm_b16_8 f2; void * f3; gm_t79rbdv4rafe5 f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_t7tp6v3a0729r;
_Static_assert(sizeof(gm_ta8qa3lgiolvh) == 72 && _Alignof(gm_ta8qa3lgiolvh) == 8 && offsetof(gm_ta8qa3lgiolvh, f0) == 0 && offsetof(gm_ta8qa3lgiolvh, f1) == 8, "layout of `Abort!Binding`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_taotsjen1vpbb v1; } f1; } gm_tad5e93bv0e6n;
_Static_assert(sizeof(gm_tagc77imt2chm) == 32 && _Alignof(gm_tagc77imt2chm) == 8 && offsetof(gm_tagc77imt2chm, f0) == 0 && offsetof(gm_tagc77imt2chm, f1) == 8, "layout of `PathPattern`");
_Static_assert(sizeof(gm_taiafe1jasg4m) == 80 && _Alignof(gm_taiafe1jasg4m) == 8 && offsetof(gm_taiafe1jasg4m, f0) == 0 && offsetof(gm_taiafe1jasg4m, f1) == 16, "layout of `(attrs: []Attribute, binding: Binding)`");
_Static_assert(sizeof(gm_taotsjen1vpbb) == 56 && _Alignof(gm_taotsjen1vpbb) == 8 && offsetof(gm_taotsjen1vpbb, f0) == 0 && offsetof(gm_taotsjen1vpbb, f1) == 48, "layout of `ParsedArm`");
_Static_assert(sizeof(gm_tapdr2ag17fh7) == 48 && _Alignof(gm_tapdr2ag17fh7) == 8 && offsetof(gm_tapdr2ag17fh7, f0) == 0 && offsetof(gm_tapdr2ag17fh7, f1) == 8, "layout of `WhenElse`");
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
_Static_assert(sizeof(gm_tcuumjkg5eni6) == 72 && _Alignof(gm_tcuumjkg5eni6) == 8 && offsetof(gm_tcuumjkg5eni6, f0) == 0 && offsetof(gm_tcuumjkg5eni6, f1) == 32, "layout of `IfBranch`");
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
_Static_assert(sizeof(gm_thk954m1ol1ig) == 32 && _Alignof(gm_thk954m1ol1ig) == 8 && offsetof(gm_thk954m1ol1ig, f0) == 0 && offsetof(gm_thk954m1ol1ig, f1) == 8, "layout of `Abort!?[]Expr`");
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; gm_t08olq97rscn3 v1; void * v2; gm_tlcl4u558l6p5 v3; void * v4; void * v5; void * v6; gm_tagc77imt2chm v7; gm_b16_8 v8; } f1; } gm_tjh3d0vamiv89;
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
_Static_assert(sizeof(gm_tjqj6atpbrqje) == 56 && _Alignof(gm_tjqj6atpbrqje) == 8 && offsetof(gm_tjqj6atpbrqje, f0) == 0 && offsetof(gm_tjqj6atpbrqje, f1) == 8, "layout of `Abort!Arm`");
_Static_assert(sizeof(gm_tjsp7bhdn2e8j) == 3 && _Alignof(gm_tjsp7bhdn2e8j) == 1 && offsetof(gm_tjsp7bhdn2e8j, f0) == 0 && offsetof(gm_tjsp7bhdn2e8j, f1) == 1, "layout of `AssignOp`");
_Static_assert(sizeof(gm_tl7hpf5nlilqq) == 56 && _Alignof(gm_tl7hpf5nlilqq) == 8 && offsetof(gm_tl7hpf5nlilqq, f0) == 0 && offsetof(gm_tl7hpf5nlilqq, f1) == 16, "layout of `Fix`");
typedef struct { gm_t3fcbuehh3bs2 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tm4pc0emhrv1g;
_Static_assert(sizeof(gm_toc4mrkn2e7o9) == 48 && _Alignof(gm_toc4mrkn2e7o9) == 8 && offsetof(gm_toc4mrkn2e7o9, f0) == 0 && offsetof(gm_toc4mrkn2e7o9, f1) == 8, "layout of `Abort!Block`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_ts686ckv8ehm2) == 40 && _Alignof(gm_ts686ckv8ehm2) == 8 && offsetof(gm_ts686ckv8ehm2, f0) == 0 && offsetof(gm_ts686ckv8ehm2, f1) == 32, "layout of `(name: Ident, ty: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t79rbdv4rafe5 v0; gm_ts686ckv8ehm2 v1; } f1; } gm_ttja7ii61nila;
typedef struct { gm_tapdr2ag17fh7 f0; uint8_t f1; uint8_t pe[7]; } gm_ttrm2ubqha4nn;
_Static_assert(sizeof(gm_t0l6vh8eupt26) == 120 && _Alignof(gm_t0l6vh8eupt26) == 8 && offsetof(gm_t0l6vh8eupt26, f0) == 0 && offsetof(gm_t0l6vh8eupt26, f1) == 40 && offsetof(gm_t0l6vh8eupt26, f2) == 56 && offsetof(gm_t0l6vh8eupt26, f3) == 64 && offsetof(gm_t0l6vh8eupt26, f4) == 104, "layout of `ForExpr`");
_Static_assert(sizeof(gm_t41cj6gvba3r8) == 96 && _Alignof(gm_t41cj6gvba3r8) == 8 && offsetof(gm_t41cj6gvba3r8, f0) == 0 && offsetof(gm_t41cj6gvba3r8, f1) == 32 && offsetof(gm_t41cj6gvba3r8, f2) == 64, "layout of `(TokenKind, TokenKind, TokenKind)`");
_Static_assert(sizeof(gm_t43d6nbdfap6p) == 112 && _Alignof(gm_t43d6nbdfap6p) == 8 && offsetof(gm_t43d6nbdfap6p, f0) == 0 && offsetof(gm_t43d6nbdfap6p, f1) == 40 && offsetof(gm_t43d6nbdfap6p, f2) == 72, "layout of `WhileStmt`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tjh3d0vamiv89 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t473rhe80jeqp;
_Static_assert(sizeof(gm_t4d1qrgh0vnq1) == 32 && _Alignof(gm_t4d1qrgh0vnq1) == 8 && offsetof(gm_t4d1qrgh0vnq1, f0) == 0 && offsetof(gm_t4d1qrgh0vnq1, f1) == 16 && offsetof(gm_t4d1qrgh0vnq1, f2) == 24, "layout of `(places: []Expr, op: AssignOp, value: ^Expr)`");
_Static_assert(sizeof(gm_t6k157sild47t) == 4 && _Alignof(gm_t6k157sild47t) == 1 && offsetof(gm_t6k157sild47t, f0) == 0 && offsetof(gm_t6k157sild47t, f1) == 3, "layout of `?AssignOp`");
_Static_assert(sizeof(gm_t7tp6v3a0729r) == 136 && _Alignof(gm_t7tp6v3a0729r) == 8 && offsetof(gm_t7tp6v3a0729r, f0) == 0 && offsetof(gm_t7tp6v3a0729r, f1) == 40 && offsetof(gm_t7tp6v3a0729r, f2) == 56 && offsetof(gm_t7tp6v3a0729r, f3) == 72 && offsetof(gm_t7tp6v3a0729r, f4) == 80 && offsetof(gm_t7tp6v3a0729r, f5) == 120, "layout of `WithExpr`");
typedef struct { gm_ttja7ii61nila f0; uint8_t f1; uint8_t pe[7]; } gm_t9t5bnrf784qu;
_Static_assert(sizeof(gm_tad5e93bv0e6n) == 64 && _Alignof(gm_tad5e93bv0e6n) == 8 && offsetof(gm_tad5e93bv0e6n, f0) == 0 && offsetof(gm_tad5e93bv0e6n, f1) == 8, "layout of `Abort!ParsedArm`");
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tjh3d0vamiv89) == 40 && _Alignof(gm_tjh3d0vamiv89) == 8 && offsetof(gm_tjh3d0vamiv89, f0) == 0 && offsetof(gm_tjh3d0vamiv89, f1) == 8, "layout of `PatternKind`");
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tjmgfr376jbv2 v11; void * v12; void * v13; void * v14; gm_t3mf58gv9kf3n v15; void * v16; gm_tlljg61a2ctgq v17; gm_t3mf58gv9kf3n v18; gm_tao63pk3r18v5 v19; gm_tioie2ju3q4ul v20; gm_tupk62cr6lbdu v21; void * v22; gm_tgtub0v94d5u5 v23; gm_tgtub0v94d5u5 v24; gm_tgtub0v94d5u5 v25; gm_t3mf58gv9kf3n v26; gm_t3mf58gv9kf3n v27; void * v28; void * v29; void * v30; void * v31; void * v32; gm_tpe1hv3fekn05 v33; void * v34; void * v35; gm_tibupt4dmcqai v36; void * v37; void * v38; void * v39; void * v40; void * v41; gm_t79rbdv4rafe5 v42; void * v43; gm_tchr52g0ema53 v44; gm_t1s75i08qtptd v45; gm_t3mf58gv9kf3n v46; gm_tet9guhev5r4u v47; } f1; } gm_tkb7965eurue0;
_Static_assert(sizeof(gm_tm4pc0emhrv1g) == 48 && _Alignof(gm_tm4pc0emhrv1g) == 8 && offsetof(gm_tm4pc0emhrv1g, f0) == 0 && offsetof(gm_tm4pc0emhrv1g, f1) == 32, "layout of `Token`");
typedef struct { void * f0; gm_t79rbdv4rafe5 f1; gm_ttrm2ubqha4nn f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_tt2g4r14evejs;
_Static_assert(sizeof(gm_ttja7ii61nila) == 48 && _Alignof(gm_ttja7ii61nila) == 8 && offsetof(gm_ttja7ii61nila, f0) == 0 && offsetof(gm_ttja7ii61nila, f1) == 8, "layout of `IfElse`");
_Static_assert(sizeof(gm_ttrm2ubqha4nn) == 56 && _Alignof(gm_ttrm2ubqha4nn) == 8 && offsetof(gm_ttrm2ubqha4nn, f0) == 0 && offsetof(gm_ttrm2ubqha4nn, f1) == 48, "layout of `?WhenElse`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t473rhe80jeqp v1; } f1; } gm_t1tajo3o764rd;
typedef struct { gm_t473rhe80jeqp f0; void * f1; } gm_t3aktd3erfnkj;
_Static_assert(sizeof(gm_t473rhe80jeqp) == 64 && _Alignof(gm_t473rhe80jeqp) == 8 && offsetof(gm_t473rhe80jeqp, f0) == 0 && offsetof(gm_t473rhe80jeqp, f1) == 8 && offsetof(gm_t473rhe80jeqp, f2) == 48, "layout of `Pattern`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tt2g4r14evejs v1; } f1; } gm_t5q7g12jsm3oo;
typedef struct { gm_b16_8 f0; gm_t9t5bnrf784qu f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t99g4dkn8rrfb;
_Static_assert(sizeof(gm_t9t5bnrf784qu) == 56 && _Alignof(gm_t9t5bnrf784qu) == 8 && offsetof(gm_t9t5bnrf784qu, f0) == 0 && offsetof(gm_t9t5bnrf784qu, f1) == 48, "layout of `?IfElse`");
typedef struct { gm_t1s75i08qtptd f0; gm_t473rhe80jeqp f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_ta5f112mc5ooq;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tkb7965eurue0 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tjvju1g01nmsh;
_Static_assert(sizeof(gm_tkb7965eurue0) == 72 && _Alignof(gm_tkb7965eurue0) == 8 && offsetof(gm_tkb7965eurue0, f0) == 0 && offsetof(gm_tkb7965eurue0, f1) == 8, "layout of `ExprKind`");
typedef struct { gm_t473rhe80jeqp f0; void * f1; void * f2; } gm_tl63sg7qvj9at;
_Static_assert(sizeof(gm_tt2g4r14evejs) == 120 && _Alignof(gm_tt2g4r14evejs) == 8 && offsetof(gm_tt2g4r14evejs, f0) == 0 && offsetof(gm_tt2g4r14evejs, f1) == 8 && offsetof(gm_tt2g4r14evejs, f2) == 48 && offsetof(gm_tt2g4r14evejs, f3) == 104, "layout of `WhenStmt`");
typedef struct { gm_t473rhe80jeqp f0; uint8_t f1; uint8_t pe[7]; } gm_tu9pbadek2rhj;
_Static_assert(sizeof(gm_t1tajo3o764rd) == 72 && _Alignof(gm_t1tajo3o764rd) == 8 && offsetof(gm_t1tajo3o764rd, f0) == 0 && offsetof(gm_t1tajo3o764rd, f1) == 8, "layout of `Abort!Pattern`");
typedef struct { gm_t1s75i08qtptd f0; gm_tjvju1g01nmsh f1; uint8_t f2; uint8_t pe[7]; } gm_t210hqmf9borq;
_Static_assert(sizeof(gm_t3aktd3erfnkj) == 72 && _Alignof(gm_t3aktd3erfnkj) == 8 && offsetof(gm_t3aktd3erfnkj, f0) == 0 && offsetof(gm_t3aktd3erfnkj, f1) == 64, "layout of `(pat: Pattern, value: ^Expr)`");
_Static_assert(sizeof(gm_t5q7g12jsm3oo) == 128 && _Alignof(gm_t5q7g12jsm3oo) == 8 && offsetof(gm_t5q7g12jsm3oo, f0) == 0 && offsetof(gm_t5q7g12jsm3oo, f1) == 8, "layout of `Abort!WhenStmt`");
_Static_assert(sizeof(gm_t99g4dkn8rrfb) == 88 && _Alignof(gm_t99g4dkn8rrfb) == 8 && offsetof(gm_t99g4dkn8rrfb, f0) == 0 && offsetof(gm_t99g4dkn8rrfb, f1) == 16 && offsetof(gm_t99g4dkn8rrfb, f2) == 72, "layout of `IfExpr`");
_Static_assert(sizeof(gm_ta5f112mc5ooq) == 120 && _Alignof(gm_ta5f112mc5ooq) == 8 && offsetof(gm_ta5f112mc5ooq, f0) == 0 && offsetof(gm_ta5f112mc5ooq, f1) == 40 && offsetof(gm_ta5f112mc5ooq, f2) == 104, "layout of `PatArg`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t3aktd3erfnkj v0; void * v1; } f1; } gm_tbt8l7se91k63;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjvju1g01nmsh v1; } f1; } gm_tghfakulimdv5;
_Static_assert(sizeof(gm_tjvju1g01nmsh) == 96 && _Alignof(gm_tjvju1g01nmsh) == 8 && offsetof(gm_tjvju1g01nmsh, f0) == 0 && offsetof(gm_tjvju1g01nmsh, f1) == 8 && offsetof(gm_tjvju1g01nmsh, f2) == 80, "layout of `Expr`");
_Static_assert(sizeof(gm_tl63sg7qvj9at) == 80 && _Alignof(gm_tl63sg7qvj9at) == 8 && offsetof(gm_tl63sg7qvj9at, f0) == 0 && offsetof(gm_tl63sg7qvj9at, f1) == 64 && offsetof(gm_tl63sg7qvj9at, f2) == 72, "layout of `(pat: Pattern, value: ^Expr, fallback: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_taiafe1jasg4m v0; gm_t4d1qrgh0vnq1 v1; void * v2; gm_tgtub0v94d5u5 v3; void * v4; gm_t43d6nbdfap6p v5; gm_tl63sg7qvj9at v6; gm_t79rbdv4rafe5 v7; } f1; } gm_tlkcd2an9gatb;
_Static_assert(sizeof(gm_tu9pbadek2rhj) == 72 && _Alignof(gm_tu9pbadek2rhj) == 8 && offsetof(gm_tu9pbadek2rhj, f0) == 0 && offsetof(gm_tu9pbadek2rhj, f1) == 64, "layout of `?Pattern`");
_Static_assert(sizeof(gm_t210hqmf9borq) == 144 && _Alignof(gm_t210hqmf9borq) == 8 && offsetof(gm_t210hqmf9borq, f0) == 0 && offsetof(gm_t210hqmf9borq, f1) == 40 && offsetof(gm_t210hqmf9borq, f2) == 136, "layout of `TupleElem`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbt8l7se91k63 v1; } f1; } gm_t6j5siipijq4i;
_Static_assert(sizeof(gm_tbt8l7se91k63) == 80 && _Alignof(gm_tbt8l7se91k63) == 8 && offsetof(gm_tbt8l7se91k63, f0) == 0 && offsetof(gm_tbt8l7se91k63, f1) == 8, "layout of `CondPart`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tlkcd2an9gatb f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_te4hbpnf5nka0;
_Static_assert(sizeof(gm_tghfakulimdv5) == 104 && _Alignof(gm_tghfakulimdv5) == 8 && offsetof(gm_tghfakulimdv5, f0) == 0 && offsetof(gm_tghfakulimdv5, f1) == 8, "layout of `Abort!Expr`");
_Static_assert(sizeof(gm_tlkcd2an9gatb) == 120 && _Alignof(gm_tlkcd2an9gatb) == 8 && offsetof(gm_tlkcd2an9gatb, f0) == 0 && offsetof(gm_tlkcd2an9gatb, f1) == 8, "layout of `StmtKind`");
typedef struct { gm_tlkcd2an9gatb f0; uint8_t f1; uint8_t pe[7]; } gm_tn7kidprbh6i3;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tlkcd2an9gatb v1; } f1; } gm_togpcjmf3fvtg;
_Static_assert(sizeof(gm_t6j5siipijq4i) == 88 && _Alignof(gm_t6j5siipijq4i) == 8 && offsetof(gm_t6j5siipijq4i, f0) == 0 && offsetof(gm_t6j5siipijq4i, f1) == 8, "layout of `Abort!CondPart`");
_Static_assert(sizeof(gm_te4hbpnf5nka0) == 144 && _Alignof(gm_te4hbpnf5nka0) == 8 && offsetof(gm_te4hbpnf5nka0, f0) == 0 && offsetof(gm_te4hbpnf5nka0, f1) == 8 && offsetof(gm_te4hbpnf5nka0, f2) == 128, "layout of `Stmt`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tn7kidprbh6i3 v1; } f1; } gm_tikd80p3n6gev;
_Static_assert(sizeof(gm_tn7kidprbh6i3) == 128 && _Alignof(gm_tn7kidprbh6i3) == 8 && offsetof(gm_tn7kidprbh6i3, f0) == 0 && offsetof(gm_tn7kidprbh6i3, f1) == 120, "layout of `?StmtKind`");
_Static_assert(sizeof(gm_togpcjmf3fvtg) == 128 && _Alignof(gm_togpcjmf3fvtg) == 8 && offsetof(gm_togpcjmf3fvtg, f0) == 0 && offsetof(gm_togpcjmf3fvtg, f1) == 8, "layout of `Abort!StmtKind`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_te4hbpnf5nka0 v1; } f1; } gm_tp2ggrdijaa14;
_Static_assert(sizeof(gm_tikd80p3n6gev) == 136 && _Alignof(gm_tikd80p3n6gev) == 8 && offsetof(gm_tikd80p3n6gev, f0) == 0 && offsetof(gm_tikd80p3n6gev, f1) == 8, "layout of `Abort!?StmtKind`");
_Static_assert(sizeof(gm_tp2ggrdijaa14) == 152 && _Alignof(gm_tp2ggrdijaa14) == 8 && offsetof(gm_tp2ggrdijaa14, f0) == 0 && offsetof(gm_tp2ggrdijaa14, f1) == 8, "layout of `Abort!Stmt`");
struct gm_fr_add_fix_edits_em0b48a {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* l */
    gm_b0_1 ret;
};
struct gm_fr_assign_op_0s1u8tb {
    gm_frame h;
    gm_t6k157sild47t ret;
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
struct gm_fr_binding_ahead_cjedtav {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_box_j4urmed {
    gm_frame h;
    gm_tjvju1g01nmsh l0; /* e */
    void * ret;
};
struct gm_fr_bump_q2i40re {
    gm_frame h;
    gm_tm4pc0emhrv1g l1; /* t */
    gm_tm4pc0emhrv1g ret;
};
struct gm_fr_eat_kw_tvv0v3e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_eat_qmock9g {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_empty_slice_3v2gjd4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5vg2n4m {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_65q32rn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_7t4k5u0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8ckfo47 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_atlcs4j {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dgpnm3t {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_g3tddrb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lmbdkhb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ojer7i1 {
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
struct gm_fr_error_expr_dhdi86k {
    gm_frame h;
    gm_tjvju1g01nmsh ret;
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
struct gm_fr_fn_2gilrjj {
    gm_frame h;
    gm_t473rhe80jeqp l0; /* pat */
    gm_t1tajo3o764rd ret;
};
struct gm_fr_fn_3cgmi89 {
    gm_frame h;
    gm_t473rhe80jeqp l0; /* pat */
    gm_t1tajo3o764rd ret;
};
struct gm_fr_fn_cv976v8 {
    gm_frame h;
    gm_te4hbpnf5nka0 l1; /* s */
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_fn_pehop12 {
    gm_frame h;
    gm_taotsjen1vpbb l0; /* a */
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_format_681ria4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_is_flat_tuple_bv2583m {
    gm_frame h;
    gm_t473rhe80jeqp l0; /* pat */
    gm_ta5f112mc5ooq l4; /* a */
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
struct gm_fr_list_d51qs68 {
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
struct gm_fr_list_jfj8aoh {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_mho6jfm {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_taqq58r {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_v5d1o9b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vp1djv1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_lo_fp82gt4 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_mk_expr_53qj7nd {
    gm_frame h;
    gm_tkb7965eurue0 l1; /* k */
    gm_tjvju1g01nmsh ret;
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
struct gm_fr_nth_is_kw_4i9ruj5 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_parse_arm_h86all4 {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* pats */
    gm_tjvju1g01nmsh l4; /* body */
    gm_tjqj6atpbrqje ret;
};
struct gm_fr_parse_arms_24fl9da {
    gm_frame h;
    void * l0; /* p */
    gm_trqfvmjtt4sij l1; /* arms */
    gm_b16_8 ret;
};
struct gm_fr_parse_binding_ojaae7v {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* names */
    gm_ta8qa3lgiolvh ret;
};
struct gm_fr_parse_block_body_1juv37t {
    gm_frame h;
    void * l0; /* p */
    gm_trqfvmjtt4sij l2; /* stmts */
    gm_b16_8 ret;
};
struct gm_fr_parse_block_tpg3f1i {
    gm_frame h;
    gm_toc4mrkn2e7o9 ret;
};
struct gm_fr_parse_capture_body_fgf89k2 {
    gm_frame h;
    gm_tghfakulimdv5 ret;
};
struct gm_fr_parse_cond_6sk4htm {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* parts */
    gm_tbt8l7se91k63 l5; /* part */
    gm_t4jn8fl3lmk5k ret;
};
struct gm_fr_parse_cond_part_5vg3hu1 {
    gm_frame h;
    void * l0; /* p */
    gm_tu9pbadek2rhj l1; /* bind */
    gm_t473rhe80jeqp l2; /* pat */
    gm_t6j5siipijq4i ret;
};
struct gm_fr_parse_cond_parts_ohqkl5k {
    gm_frame h;
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_parse_defer_body_log60it {
    gm_frame h;
    gm_tlkcd2an9gatb l2; /* k */
    gm_tp2ggrdijaa14 ret;
};
struct gm_fr_parse_expr_or_assign_btc70ah {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* places */
    gm_togpcjmf3fvtg ret;
};
struct gm_fr_parse_for_q8vk3da {
    gm_frame h;
    gm_t1s75i08qtptd l1; /* label */
    gm_trqfvmjtt4sij l4; /* pats */
    gm_t79rbdv4rafe5 l6; /* body */
    gm_tghfakulimdv5 ret;
};
struct gm_fr_parse_if_shktfou {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* branches */
    gm_t9t5bnrf784qu l4; /* else_ */
    gm_tghfakulimdv5 ret;
};
struct gm_fr_parse_installs_opt_id008ej {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* terms */
    gm_thk954m1ol1ig ret;
};
struct gm_fr_parse_labeled_block_s1cpmi0 {
    gm_frame h;
    gm_t1s75i08qtptd l1; /* label */
    gm_toc4mrkn2e7o9 ret;
};
struct gm_fr_parse_let_else_e2n01r7 {
    gm_frame h;
    void * l0; /* p */
    gm_t473rhe80jeqp l1; /* pat */
    gm_tjvju1g01nmsh l2; /* value */
    gm_tjmgfr376jbv2 l3; /* e */
    gm_tikd80p3n6gev ret;
};
struct gm_fr_parse_match_1lcgsrh {
    gm_frame h;
    gm_tghfakulimdv5 ret;
};
struct gm_fr_parse_name_stmt_nb6mtgu {
    gm_frame h;
    gm_tlkcd2an9gatb l2; /* k */
    gm_togpcjmf3fvtg ret;
};
struct gm_fr_parse_rhs_9susfpi {
    gm_frame h;
    gm_tjvju1g01nmsh l2; /* first */
    gm_trqfvmjtt4sij l3; /* elems */
    gm_tghfakulimdv5 ret;
};
struct gm_fr_parse_stmt_40aalpm {
    gm_frame h;
    gm_tlkcd2an9gatb l2; /* k */
    gm_tp2ggrdijaa14 ret;
};
struct gm_fr_parse_stmt_kind_tji0utd {
    gm_frame h;
    gm_te4hbpnf5nka0 l3; /* body */
    gm_tlkcd2an9gatb l4; /* k */
    gm_togpcjmf3fvtg ret;
};
struct gm_fr_parse_when_stmt_a9ra0gh {
    gm_frame h;
    gm_t79rbdv4rafe5 l3; /* then */
    gm_ttrm2ubqha4nn l4; /* else_ */
    gm_t5q7g12jsm3oo ret;
};
struct gm_fr_parse_while_gvp1mcm {
    gm_frame h;
    gm_t1s75i08qtptd l1; /* label */
    gm_t79rbdv4rafe5 l3; /* body */
    gm_togpcjmf3fvtg ret;
};
struct gm_fr_parse_with_hlmj8pt {
    gm_frame h;
    gm_t1s75i08qtptd l1; /* label */
    gm_trqfvmjtt4sij l4; /* handlers */
    gm_trqfvmjtt4sij l5; /* installs */
    gm_t79rbdv4rafe5 l7; /* body */
    gm_tghfakulimdv5 ret;
};
struct gm_fr_pop_vr08sii {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_push_0ie7e7i {
    gm_frame h;
    gm_tcuumjkg5eni6 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_0o3323p {
    gm_frame h;
    gm_tl7hpf5nlilqq l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_bpovr2k {
    gm_frame h;
    gm_tndsf0a4f4lj0 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_d6c76ud {
    gm_frame h;
    gm_te4hbpnf5nka0 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_d943vgp {
    gm_frame h;
    gm_tjvju1g01nmsh l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_eb7kbhp {
    gm_frame h;
    gm_tbt8l7se91k63 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_k96mobn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_l8mrumu {
    gm_frame h;
    gm_t210hqmf9borq l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_nnonkr8 {
    gm_frame h;
    gm_t473rhe80jeqp l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_s5rtia7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_sp4rdql {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_47d6kh3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_4bta8ne {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_58vn30g {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_61fb705 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h08har5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h9tbucc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_igbb8pf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j84rt9h {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ljd0ph4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_svv4jpn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_urfcki5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reject_assign_after_cond_utj4j69 {
    gm_frame h;
    gm_t4gut2c9fj1kt l2; /* d */
    gm_t9qkh0rsooc8d ret;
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
struct gm_fr_report_typed_const_2a0dvl9 {
    gm_frame h;
    gm_t4gut2c9fj1kt l4; /* d */
    gm_trqfvmjtt4sij l5; /* edits */
    gm_b0_1 ret;
};
struct gm_fr_set_restr_p85qqmv {
    gm_frame h;
    gm_toh0ootodhjue ret;
};
struct gm_fr_span_bm4ll8d {
    gm_frame h;
    gm_tl874t2atnlh3 ret;
};
struct gm_fr_span_from_1sqap0o {
    gm_frame h;
    gm_tl874t2atnlh3 ret;
};
struct gm_fr_tok_ai6sc12 {
    gm_frame h;
    void * ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq2ceic3f8rp(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbdg26q4aml(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbihgc69jv3(const uint8_t *a, const uint8_t *b);
inline bool gm_eqk7n1cdvnss(const uint8_t *a, const uint8_t *b);
inline bool gm_eqpa2btif7eh(const uint8_t *a, const uint8_t *b);
inline bool gm_eqrv7v3j3o54(const uint8_t *a, const uint8_t *b);
inline bool gm_eqt7ftn1841u(const uint8_t *a, const uint8_t *b);
inline bool gm_eqv3tj1pu43g(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_edits_em0b48a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t6k157sild47t gm_f_assign_op_0s1u8tb(const void * a0);
__attribute__((aligned(4))) gm_t6k157sild47t gm_f_assign_op_0s1u8tb_c(gm_t3fcbuehh3bs2 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_at_54906rm(void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) uint8_t gm_f_at_kw_p0r3sr9(void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) uint8_t gm_f_at_word_18dnh5f(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_binding_ahead_cjedtav(void * a0);
__attribute__((aligned(4))) uint8_t gm_f_binds_ahead_e3p74o2(void * a0);
inline __attribute__((aligned(4))) void * gm_f_box_j4urmed(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_bump_q2i40re(void *gm_out, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_describe_rhl0asi(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_eat_kw_tvv0v3e(void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) uint8_t gm_f_eat_qmock9g(void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3v2gjd4(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5vg2n4m(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_65q32rn(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7t4k5u0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8ckfo47(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_atlcs4j(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dgpnm3t(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lmbdkhb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ojer7i1(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s801pu6(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_end_member_14ofua7(void *env, gm_node *cx, gm_node *inst, void * a0, gm_taari1s0m51a7 a1, uint8_t a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_enter_5bf793b(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_error_expr_dhdi86k(void *gm_out, void * a0, gm_cseahvg8v7p0vs a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_t0u0j6voh3loe gm_f_expect_ijgfrs1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t0u0j6voh3loe gm_f_expect_kw_7kbmp0i(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_expect_terminator_f7kp9sk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_expected_5famfb9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_1eek7pr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fail_diag_u0q4kp3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fail_e5kqpus(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_fn_2gilrjj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_fn_3cgmi89(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_fn_cv976v8(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_fn_pehop12(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_681ria4(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void * gm_f_generic_type_function_r93le2n(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_flat_tuple_bv2583m(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_flat_tuple_bv2583m_c(gm_t473rhe80jeqp a0);
inline __attribute__((aligned(4))) void gm_f_kind_k239kpg(void *gm_out, void * a0);
inline __attribute__((aligned(4))) void gm_f_leave_rb20u32(void * a0);
inline __attribute__((aligned(4))) void gm_f_list_58nr42v(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_d51qs68(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_fvvkq82(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jekodor(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jfj8aoh(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_mho6jfm(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_taqq58r(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) uint32_t gm_f_lo_fp82gt4(void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_members_oq7gs8i(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_closure a2);
inline __attribute__((aligned(4))) void gm_f_mk_expr_53qj7nd(void *gm_out, void * a0, const void * a1, gm_cseahvg8v7p0vs a2);
__attribute__((aligned(4))) void * gm_f_new_0oj2e9g(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_5bcttcf(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_7hdc0s2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_lrokjci(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_qlsqbft(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ulodmu9(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_next_id_a7upaf4(void * a0);
inline __attribute__((aligned(4))) void gm_f_nth_c0r2nvs(void *gm_out, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_nth_is_3fgqmcb(void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2);
inline __attribute__((aligned(4))) uint8_t gm_f_nth_is_kw_4i9ruj5(void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) uint8_t gm_f_nth_is_name_oqhoobd(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_parse_arm_h86all4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_arm_revised_ndkgrfu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_arms_24fl9da(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_attrs_imvfdlq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_binding_ojaae7v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_parse_block_body_1juv37t(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_block_expr_0j6b78q(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_block_tpg3f1i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_parse_capture_body_fgf89k2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_cond_6sk4htm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_cond_part_5vg3hu1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_parse_cond_parts_ohqkl5k(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_parse_defer_body_log60it(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_expr_bkb2n6e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_expr_or_assign_btc70ah(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_for_q8vk3da(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_parse_head_expr_6sofdhn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_ident_n2c6b75(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_parse_if_revised_2gdqb93(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_if_shktfou(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_installs_opt_id008ej(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_labeled_block_s1cpmi0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_parse_let_else_e2n01r7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_match_1lcgsrh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_name_figjvbe(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_parse_name_stmt_nb6mtgu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_pattern_mggn9o4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_rhs_9susfpi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_parse_seq_until_4te5n7g(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) void gm_f_parse_stmt_40aalpm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_stmt_kind_tji0utd(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_type_2m93dtq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_type_in_bvi7uav(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_toh0ootodhjue a1);
__attribute__((aligned(4))) void gm_f_parse_when_stmt_a9ra0gh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_while_gvp1mcm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_parse_with_hlmj8pt(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_vr08sii(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0ie7e7i(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bpovr2k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_eb7kbhp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k96mobn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l8mrumu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_nnonkr8(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s5rtia7(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_sp4rdql(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_recover_to_stmt_end_freq9f3(void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_47d6kh3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4bta8ne(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h9tbucc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_igbb8pf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j84rt9h(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ljd0ph4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_svv4jpn(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_reject_assign_after_cond_utj4j69(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_diag_big1nsf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_djvi2hf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_report_typed_const_2a0dvl9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tl874t2atnlh3 a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_cs3cuou245tr5f gm_f_set_restr_p85qqmv(void * a0, gm_cs3cuou245tr5f a1);
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_bm4ll8d(void * a0);
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_from_1sqap0o(void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_speculate_j6q99ri(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1);
__attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_to_c2nvemb(gm_cseahvg8v7p0vs a0, gm_cseahvg8v7p0vs a1);
inline __attribute__((aligned(4))) void * gm_f_tok_ai6sc12(void * a0);
extern uint8_t gm_k0k31ic9i5v[40] __attribute__((aligned(8)));
extern uint8_t gm_k5evmv20cq6[40] __attribute__((aligned(8)));
extern uint8_t gm_k8hc4433gid[40] __attribute__((aligned(8)));
extern uint8_t gm_k8mabp7dqnl[40] __attribute__((aligned(8)));
extern uint8_t gm_kd91nmj1ium[40] __attribute__((aligned(8)));
extern uint8_t gm_kng8rs5fl5g[40] __attribute__((aligned(8)));
extern uint8_t gm_kobp599b5f0[40] __attribute__((aligned(8)));
extern uint8_t gm_kpf1qiblr6l[40] __attribute__((aligned(8)));
extern const uint8_t gm_s1asl1e1tvb0k[2];
extern const uint8_t gm_s1pvh8pfrs3ir[7];
extern const uint8_t gm_s2fp7iapio2lo[11];
extern const uint8_t gm_s2urait735ofq[5];
extern const uint8_t gm_s5dpb04jti9nb[17];
extern const uint8_t gm_s688e8m4pgcda[6];
extern const uint8_t gm_s7rk1k9jrjscv[81];
extern const uint8_t gm_s7uksg2gnjrvn[122];
extern const uint8_t gm_s8m5q4i8uoe5j[6];
extern const uint8_t gm_s9akpbuv78p3m[109];
extern const uint8_t gm_scnb11g2ghrd0[35];
extern const uint8_t gm_sd48v0fh5kl37[24];
extern const uint8_t gm_sdl8mgtvebfcs[3];
extern const uint8_t gm_sgpdmvc9s0d2p[3];
extern const uint8_t gm_shs874j97ior1[14];
extern const uint8_t gm_sitbu884cbr46[96];
extern const uint8_t gm_sj486prdcn2go[14];
extern const uint8_t gm_sk2sae8qmnmbb[31];
extern const uint8_t gm_skprsag8qovlp[22];
extern const uint8_t gm_sl8fmedd9kk64[34];
extern const uint8_t gm_smooaouqmm8dj[2];
extern const uint8_t gm_snemlnnsbdb13[46];
extern const uint8_t gm_so7em1q8clnib[8];
extern const uint8_t gm_solmvcv01i5lk[23];
extern const uint8_t gm_sp69n8gsguhfh[77];
extern const uint8_t gm_sp796mgrgp4mj[45];
extern const uint8_t gm_sqqchbbg20g4j[95];
extern const char gm_src2ah81i3aa8hm[];
extern const char gm_srcp33bek143l58[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcuiab49hlgv7g[];
extern const uint8_t gm_srtg8phk0usu8[18];
extern const uint8_t gm_ssce05hnjd595[32];
extern const uint8_t gm_ssp6molhm7a6p[38];
extern const uint8_t gm_stna0ubmss8p6[48];
extern const gm_tmpl gm_tpljtd2ora02kne;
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
        gm_trap("no match arm matched the scrutinee", gm_srcuiab49hlgv7g, 179, 58);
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
    void * t2 = gm_f_new_ve8bb01((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l0)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kng8rs5fl5g)));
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
        uint8_t t5 = (uint8_t)(!(t4 == ((uint8_t)10ULL)));
        gm_t3fcbuehh3bs2 t6 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&F.l1));
        gm_t3fcbuehh3bs2 t7;
        GM_ST(uint8_t, (uint8_t *)&t7 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t7 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t7 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t7 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t7 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t7 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)10ULL));
        if (t5) {
            void * t8 = gm_l0;
            void * t9 = gm_l0;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 72));
            uint64_t r11; bool o12 = __builtin_add_overflow(t10, ((uint64_t)1ULL), &r11);
            if (o12) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 145, 9);
            uint64_t t13 = r11;
            GM_ST(uint64_t, (((uint8_t *)t8) + 72), t13);
            {
                uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t15 = (uint8_t)(!(t14 == ((uint8_t)9ULL)));
                gm_t3fcbuehh3bs2 t16 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&F.l1));
                gm_t3fcbuehh3bs2 t17;
                GM_ST(uint8_t, (uint8_t *)&t17 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t17 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t17 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t17 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&t17 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t17 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)9ULL));
                if (t15) {
                    void * t18 = gm_l0;
                    uint32_t t19 = GM_LD(uint32_t, ((((uint8_t *)&F.l1) + 32) + 8));
                    GM_ST(uint32_t, (((uint8_t *)t18) + 80), t19);
                }
            }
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
inline __attribute__((aligned(4))) uint8_t gm_f_eat_kw_tvv0v3e(void * a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_eat_kw_tvv0v3e F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 78u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    uint8_t t4 = gm_f_at_kw_p0r3sr9(t2, t3);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 697, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5vg2n4m(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_5vg2n4m F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 24)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_65q32rn(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_65q32rn F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 32)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7t4k5u0(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_7t4k5u0 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 64)));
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 697, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_atlcs4j(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_atlcs4j F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 72)));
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 697, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 697, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lmbdkhb(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lmbdkhb F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 80)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ojer7i1(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ojer7i1 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 72)));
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 697, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 697, 10);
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
    gm_tkb7965eurue0 t4;
    memset(&t4, 0, sizeof t4);
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)51ULL));
    gm_f_mk_expr_53qj7nd((void *)&(*(gm_tjvju1g01nmsh *)gm_out), t2, &t4, GM_CONV(gm_cseahvg8v7p0vs, t3));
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
    if (o6) gm_trap("integer overflow in `-`", gm_srcuiab49hlgv7g, 446, 5);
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
inline __attribute__((aligned(4))) void gm_f_list_d51qs68(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_d51qs68 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_5vg2n4m();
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
inline __attribute__((aligned(4))) void gm_f_list_jfj8aoh(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jfj8aoh F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_7t4k5u0();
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
inline __attribute__((aligned(4))) void gm_f_list_mho6jfm(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_mho6jfm F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_65q32rn();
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
inline __attribute__((aligned(4))) void gm_f_list_taqq58r(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_taqq58r F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ojer7i1();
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
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_v5d1o9b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lmbdkhb();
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
    gm_tkb7965eurue0 t5 = GM_LD(gm_tkb7965eurue0, ((uint8_t *)&F.l1));
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tjvju1g01nmsh *)gm_out) + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tjvju1g01nmsh *)gm_out) + 92, 0);
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_tjvju1g01nmsh *)gm_out) + 0), t3);
    GM_ST(gm_tkb7965eurue0, ((uint8_t *)&(*(gm_tjvju1g01nmsh *)gm_out) + 8), t5);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_tjvju1g01nmsh *)gm_out) + 80), t4);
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
    if (o12) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 455, 5);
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
    if (o9) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 134, 70);
    uint64_t t10 = r8;
    void * t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t11) + 8) + 8));
    uint64_t r13; bool o14 = __builtin_sub_overflow(t12, ((uint64_t)1ULL), &r13);
    if (o14) gm_trap("integer overflow in `-`", gm_srcuiab49hlgv7g, 134, 85);
    uint64_t t15 = r13;
    uint64_t t16 = (t10 < t15 ? t10 : t15);
    if ((uintptr_t)t16 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t16, t4, gm_srcuiab49hlgv7g, 134, 62);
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
inline __attribute__((aligned(4))) uint8_t gm_f_nth_is_kw_4i9ruj5(void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_nth_is_kw_4i9ruj5 F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* n */
    gm_t9qkh0rsooc8d gm_l2; /* k */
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
    uint8_t t7 = (uint8_t)(t6 == ((uint8_t)2ULL));
    if (t7) {
        gm_t9qkh0rsooc8d t8 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t4) + 8));
        t7 = (uint8_t)gm_eq2ceic3f8rp(((uint8_t *)&t8), ((uint8_t *)&t5));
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
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)2ULL));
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
inline __attribute__((aligned(4))) void gm_f_parse_capture_body_fgf89k2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_capture_body_fgf89k2 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 34u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)66ULL));
    uint8_t t4 = gm_f_at_54906rm(t2, t3);
    if (t4) {
        void * t5 = gm_l0;
        gm_f_parse_block_expr_0j6b78q((void *)&(*(gm_tghfakulimdv5 *)gm_out), (void *)NULL, cx, NULL, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    void * t6 = gm_l0;
    gm_f_parse_expr_bkb2n6e((void *)&(*(gm_tghfakulimdv5 *)gm_out), (void *)NULL, cx, NULL, t6);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_vr08sii(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_vr08sii F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    gm_b16_8 gm_l2; /* x */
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
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((uint8_t *)t6));
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t6) + 8));
    uint64_t t9 = gm_l1;
    uint64_t r10; bool o11 = __builtin_sub_overflow(t9, ((uint64_t)1ULL), &r10);
    if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 152, 18);
    uint64_t t12 = r10;
    if ((uintptr_t)t12 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t12, t8, gm_srcrgc9bkquf6nr, 152, 10);
    gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t7) + (uintptr_t)t12 * 16));
    gm_l2 = t13;
    void * t14 = gm_l0;
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t15) + 8));
    uint64_t t18 = gm_l1;
    uint64_t r19; bool o20 = __builtin_sub_overflow(t18, ((uint64_t)1ULL), &r19);
    if (o20) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 153, 26);
    uint64_t t21 = r19;
    uint64_t t22 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t23 = (uintptr_t)t21;
    if (t22 > t23 || t23 > (uintptr_t)t17) gm_trap_slice(t22, t23, t17, gm_srcrgc9bkquf6nr, 153, 15);
    uint64_t t24 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t25;
    GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
    GM_ST(gm_b16_8, ((uint8_t *)t14), t25);
    gm_b16_8 t26 = gm_l2;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t26);
    ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0ie7e7i(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0ie7e7i F;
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
        gm_b16_8 t9 = gm_f_empty_slice_ojer7i1();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_igbb8pf((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 72), ((uint8_t *)a1), 72);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 72)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bpovr2k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_bpovr2k F;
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
        gm_b16_8 t9 = gm_f_empty_slice_3v2gjd4();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h9tbucc((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_eb7kbhp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_eb7kbhp F;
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
        gm_b16_8 t9 = gm_f_empty_slice_lmbdkhb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_4bta8ne((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 80), ((uint8_t *)&F.l1), 80);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k96mobn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_k96mobn F;
    void * gm_l0; /* l */
    gm_tbgd14esf0jvi gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_s801pu6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_urfcki5((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_nnonkr8(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_nnonkr8 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_7t4k5u0();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_j84rt9h((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 64), ((uint8_t *)&F.l1), 64);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 64)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s5rtia7(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_s5rtia7 F;
    void * gm_l0; /* l */
    gm_t08olq97rscn3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_65q32rn();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ljd0ph4((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_sp4rdql(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_sp4rdql F;
    void * gm_l0; /* l */
    gm_th2lqbo77pvsc gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_5vg2n4m();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_svv4jpn((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4bta8ne(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_4bta8ne F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h9tbucc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h9tbucc F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_igbb8pf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_igbb8pf F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)72ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j84rt9h(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_j84rt9h F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ljd0ph4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ljd0ph4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_svv4jpn(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_svv4jpn F;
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
    if (o6) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 268, 5);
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
    if (o6) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 262, 5);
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
    if (o10) gm_trap("integer overflow in `-`", gm_srcuiab49hlgv7g, 130, 73);
    uint64_t t11 = r9;
    uint64_t t12 = (t6 < t11 ? t6 : t11);
    if ((uintptr_t)t12 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t12, t4, gm_srcuiab49hlgv7g, 130, 56);
    void * t13 = (void *)(((uint8_t *)t3) + (uintptr_t)t12 * 48);
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t6k157sild47t gm_f_assign_op_0s1u8tb(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_assign_op_0s1u8tb F;
    gm_t3fcbuehh3bs2 gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 309u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t6k157sild47t gm_l1;
    {
        {
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)8ULL));
            if (!t24) {
                goto gm_lb2;
            }
            uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)22ULL));
            if (!t26) {
                goto gm_lb2;
            }
            gm_tjsp7bhdn2e8j t27;
            GM_ST(uint8_t, (uint8_t *)&t27 + 1, 0);
            GM_ST(uint8_t, (uint8_t *)&t27 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)0ULL));
            gm_t6k157sild47t t28;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t28), t27);
            ((uint8_t *)&t28)[3] = 1;
            gm_l1 = t28;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)8ULL));
            if (!t30) {
                goto gm_lb3;
            }
            uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)23ULL));
            if (!t32) {
                goto gm_lb3;
            }
            gm_t9qkh0rsooc8d t33;
            GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)0ULL));
            gm_ts6oqppjh0ba3 t34;
            GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)0ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 1), t33);
            gm_tjsp7bhdn2e8j t35;
            GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t35 + 1), t34);
            gm_t6k157sild47t t36;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t36), t35);
            ((uint8_t *)&t36)[3] = 1;
            gm_l1 = t36;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t38 = (uint8_t)(t37 == ((uint8_t)8ULL));
            if (!t38) {
                goto gm_lb4;
            }
            uint8_t t39 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)24ULL));
            if (!t40) {
                goto gm_lb4;
            }
            gm_t9qkh0rsooc8d t41;
            GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)0ULL));
            gm_ts6oqppjh0ba3 t42;
            GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)1ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t42 + 1), t41);
            gm_tjsp7bhdn2e8j t43;
            GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t43 + 1), t42);
            gm_t6k157sild47t t44;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t44), t43);
            ((uint8_t *)&t44)[3] = 1;
            gm_l1 = t44;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t46 = (uint8_t)(t45 == ((uint8_t)8ULL));
            if (!t46) {
                goto gm_lb5;
            }
            uint8_t t47 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)25ULL));
            if (!t48) {
                goto gm_lb5;
            }
            gm_t9qkh0rsooc8d t49;
            GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)0ULL));
            gm_ts6oqppjh0ba3 t50;
            GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)2ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t50 + 1), t49);
            gm_tjsp7bhdn2e8j t51;
            GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t51 + 1), t50);
            gm_t6k157sild47t t52;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t52), t51);
            ((uint8_t *)&t52)[3] = 1;
            gm_l1 = t52;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t54 = (uint8_t)(t53 == ((uint8_t)8ULL));
            if (!t54) {
                goto gm_lb6;
            }
            uint8_t t55 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t56 = (uint8_t)(t55 == ((uint8_t)26ULL));
            if (!t56) {
                goto gm_lb6;
            }
            gm_ts6oqppjh0ba3 t57;
            GM_ST(uint8_t, (uint8_t *)&t57 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)4ULL));
            gm_tjsp7bhdn2e8j t58;
            GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t58 + 1), t57);
            gm_t6k157sild47t t59;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t59), t58);
            ((uint8_t *)&t59)[3] = 1;
            gm_l1 = t59;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t61 = (uint8_t)(t60 == ((uint8_t)8ULL));
            if (!t61) {
                goto gm_lb7;
            }
            uint8_t t62 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)27ULL));
            if (!t63) {
                goto gm_lb7;
            }
            gm_ts6oqppjh0ba3 t64;
            GM_ST(uint8_t, (uint8_t *)&t64 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)5ULL));
            gm_tjsp7bhdn2e8j t65;
            GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t65 + 1), t64);
            gm_t6k157sild47t t66;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t66), t65);
            ((uint8_t *)&t66)[3] = 1;
            gm_l1 = t66;
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)8ULL));
            if (!t68) {
                goto gm_lb8;
            }
            uint8_t t69 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t70 = (uint8_t)(t69 == ((uint8_t)28ULL));
            if (!t70) {
                goto gm_lb8;
            }
            gm_t9qkh0rsooc8d t71;
            GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)0ULL));
            gm_ts6oqppjh0ba3 t72;
            GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)3ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t72 + 1), t71);
            gm_tjsp7bhdn2e8j t73;
            GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t73 + 1), t72);
            gm_t6k157sild47t t74;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t74), t73);
            ((uint8_t *)&t74)[3] = 1;
            gm_l1 = t74;
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t76 = (uint8_t)(t75 == ((uint8_t)8ULL));
            if (!t76) {
                goto gm_lb9;
            }
            uint8_t t77 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t78 = (uint8_t)(t77 == ((uint8_t)29ULL));
            if (!t78) {
                goto gm_lb9;
            }
            gm_ts6oqppjh0ba3 t79;
            GM_ST(uint8_t, (uint8_t *)&t79 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)6ULL));
            gm_tjsp7bhdn2e8j t80;
            GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t80 + 1), t79);
            gm_t6k157sild47t t81;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t81), t80);
            ((uint8_t *)&t81)[3] = 1;
            gm_l1 = t81;
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t83 = (uint8_t)(t82 == ((uint8_t)8ULL));
            if (!t83) {
                goto gm_lb10;
            }
            uint8_t t84 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t85 = (uint8_t)(t84 == ((uint8_t)30ULL));
            if (!t85) {
                goto gm_lb10;
            }
            gm_ts6oqppjh0ba3 t86;
            GM_ST(uint8_t, (uint8_t *)&t86 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)7ULL));
            gm_tjsp7bhdn2e8j t87;
            GM_ST(uint8_t, ((uint8_t *)&t87 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t87 + 1), t86);
            gm_t6k157sild47t t88;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t88), t87);
            ((uint8_t *)&t88)[3] = 1;
            gm_l1 = t88;
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t90 = (uint8_t)(t89 == ((uint8_t)8ULL));
            if (!t90) {
                goto gm_lb11;
            }
            uint8_t t91 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t92 = (uint8_t)(t91 == ((uint8_t)31ULL));
            if (!t92) {
                goto gm_lb11;
            }
            gm_ts6oqppjh0ba3 t93;
            GM_ST(uint8_t, (uint8_t *)&t93 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)8ULL));
            gm_tjsp7bhdn2e8j t94;
            GM_ST(uint8_t, ((uint8_t *)&t94 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t94 + 1), t93);
            gm_t6k157sild47t t95;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t95), t94);
            ((uint8_t *)&t95)[3] = 1;
            gm_l1 = t95;
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t97 = (uint8_t)(t96 == ((uint8_t)8ULL));
            if (!t97) {
                goto gm_lb12;
            }
            uint8_t t98 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t99 = (uint8_t)(t98 == ((uint8_t)32ULL));
            if (!t99) {
                goto gm_lb12;
            }
            gm_ts6oqppjh0ba3 t100;
            GM_ST(uint8_t, (uint8_t *)&t100 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)9ULL));
            gm_tjsp7bhdn2e8j t101;
            GM_ST(uint8_t, ((uint8_t *)&t101 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t101 + 1), t100);
            gm_t6k157sild47t t102;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t102), t101);
            ((uint8_t *)&t102)[3] = 1;
            gm_l1 = t102;
            goto gm_lb1;
        }
gm_lb12:;
        {
            uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t104 = (uint8_t)(t103 == ((uint8_t)8ULL));
            if (!t104) {
                goto gm_lb13;
            }
            uint8_t t105 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t106 = (uint8_t)(t105 == ((uint8_t)33ULL));
            if (!t106) {
                goto gm_lb13;
            }
            gm_t9qkh0rsooc8d t107;
            GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)1ULL));
            gm_ts6oqppjh0ba3 t108;
            GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)0ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t108 + 1), t107);
            gm_tjsp7bhdn2e8j t109;
            GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t109 + 1), t108);
            gm_t6k157sild47t t110;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t110), t109);
            ((uint8_t *)&t110)[3] = 1;
            gm_l1 = t110;
            goto gm_lb1;
        }
gm_lb13:;
        {
            uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t112 = (uint8_t)(t111 == ((uint8_t)8ULL));
            if (!t112) {
                goto gm_lb14;
            }
            uint8_t t113 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t114 = (uint8_t)(t113 == ((uint8_t)34ULL));
            if (!t114) {
                goto gm_lb14;
            }
            gm_t9qkh0rsooc8d t115;
            GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)1ULL));
            gm_ts6oqppjh0ba3 t116;
            GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)1ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t116 + 1), t115);
            gm_tjsp7bhdn2e8j t117;
            GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t117 + 1), t116);
            gm_t6k157sild47t t118;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t118), t117);
            ((uint8_t *)&t118)[3] = 1;
            gm_l1 = t118;
            goto gm_lb1;
        }
gm_lb14:;
        {
            uint8_t t119 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t120 = (uint8_t)(t119 == ((uint8_t)8ULL));
            if (!t120) {
                goto gm_lb15;
            }
            uint8_t t121 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t122 = (uint8_t)(t121 == ((uint8_t)35ULL));
            if (!t122) {
                goto gm_lb15;
            }
            gm_t9qkh0rsooc8d t123;
            GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)1ULL));
            gm_ts6oqppjh0ba3 t124;
            GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)2ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t124 + 1), t123);
            gm_tjsp7bhdn2e8j t125;
            GM_ST(uint8_t, ((uint8_t *)&t125 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t125 + 1), t124);
            gm_t6k157sild47t t126;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t126), t125);
            ((uint8_t *)&t126)[3] = 1;
            gm_l1 = t126;
            goto gm_lb1;
        }
gm_lb15:;
        {
            uint8_t t127 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t128 = (uint8_t)(t127 == ((uint8_t)8ULL));
            if (!t128) {
                goto gm_lb16;
            }
            uint8_t t129 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t130 = (uint8_t)(t129 == ((uint8_t)36ULL));
            if (!t130) {
                goto gm_lb16;
            }
            gm_t9qkh0rsooc8d t131;
            GM_ST(uint8_t, ((uint8_t *)&t131 + 0), ((uint8_t)1ULL));
            gm_ts6oqppjh0ba3 t132;
            GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)3ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t132 + 1), t131);
            gm_tjsp7bhdn2e8j t133;
            GM_ST(uint8_t, ((uint8_t *)&t133 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t133 + 1), t132);
            gm_t6k157sild47t t134;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t134), t133);
            ((uint8_t *)&t134)[3] = 1;
            gm_l1 = t134;
            goto gm_lb1;
        }
gm_lb16:;
        {
            uint8_t t135 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t136 = (uint8_t)(t135 == ((uint8_t)8ULL));
            if (!t136) {
                goto gm_lb17;
            }
            uint8_t t137 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t138 = (uint8_t)(t137 == ((uint8_t)37ULL));
            if (!t138) {
                goto gm_lb17;
            }
            gm_t9qkh0rsooc8d t139;
            GM_ST(uint8_t, ((uint8_t *)&t139 + 0), ((uint8_t)2ULL));
            gm_ts6oqppjh0ba3 t140;
            GM_ST(uint8_t, ((uint8_t *)&t140 + 0), ((uint8_t)0ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t140 + 1), t139);
            gm_tjsp7bhdn2e8j t141;
            GM_ST(uint8_t, ((uint8_t *)&t141 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t141 + 1), t140);
            gm_t6k157sild47t t142;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t142), t141);
            ((uint8_t *)&t142)[3] = 1;
            gm_l1 = t142;
            goto gm_lb1;
        }
gm_lb17:;
        {
            uint8_t t143 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t144 = (uint8_t)(t143 == ((uint8_t)8ULL));
            if (!t144) {
                goto gm_lb18;
            }
            uint8_t t145 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t146 = (uint8_t)(t145 == ((uint8_t)38ULL));
            if (!t146) {
                goto gm_lb18;
            }
            gm_t9qkh0rsooc8d t147;
            GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)2ULL));
            gm_ts6oqppjh0ba3 t148;
            GM_ST(uint8_t, ((uint8_t *)&t148 + 0), ((uint8_t)1ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t148 + 1), t147);
            gm_tjsp7bhdn2e8j t149;
            GM_ST(uint8_t, ((uint8_t *)&t149 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t149 + 1), t148);
            gm_t6k157sild47t t150;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t150), t149);
            ((uint8_t *)&t150)[3] = 1;
            gm_l1 = t150;
            goto gm_lb1;
        }
gm_lb18:;
        {
            uint8_t t151 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t152 = (uint8_t)(t151 == ((uint8_t)8ULL));
            if (!t152) {
                goto gm_lb19;
            }
            uint8_t t153 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t154 = (uint8_t)(t153 == ((uint8_t)39ULL));
            if (!t154) {
                goto gm_lb19;
            }
            gm_t9qkh0rsooc8d t155;
            GM_ST(uint8_t, ((uint8_t *)&t155 + 0), ((uint8_t)2ULL));
            gm_ts6oqppjh0ba3 t156;
            GM_ST(uint8_t, ((uint8_t *)&t156 + 0), ((uint8_t)2ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t156 + 1), t155);
            gm_tjsp7bhdn2e8j t157;
            GM_ST(uint8_t, ((uint8_t *)&t157 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t157 + 1), t156);
            gm_t6k157sild47t t158;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t158), t157);
            ((uint8_t *)&t158)[3] = 1;
            gm_l1 = t158;
            goto gm_lb1;
        }
gm_lb19:;
        {
            uint8_t t159 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t160 = (uint8_t)(t159 == ((uint8_t)8ULL));
            if (!t160) {
                goto gm_lb20;
            }
            uint8_t t161 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t162 = (uint8_t)(t161 == ((uint8_t)40ULL));
            if (!t162) {
                goto gm_lb20;
            }
            gm_t9qkh0rsooc8d t163;
            GM_ST(uint8_t, ((uint8_t *)&t163 + 0), ((uint8_t)2ULL));
            gm_ts6oqppjh0ba3 t164;
            GM_ST(uint8_t, ((uint8_t *)&t164 + 0), ((uint8_t)3ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t164 + 1), t163);
            gm_tjsp7bhdn2e8j t165;
            GM_ST(uint8_t, ((uint8_t *)&t165 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t165 + 1), t164);
            gm_t6k157sild47t t166;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t166), t165);
            ((uint8_t *)&t166)[3] = 1;
            gm_l1 = t166;
            goto gm_lb1;
        }
gm_lb20:;
        {
            gm_t6k157sild47t t167;
            memset(&t167, 0, sizeof t167);
            gm_l1 = t167;
            goto gm_lb1;
        }
gm_lb21:;
        gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 4, 58);
    }
gm_lb1:;
    gm_t6k157sild47t t168 = gm_l1;
    F.ret = t168;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t6k157sild47t gm_f_assign_op_0s1u8tb_c(gm_t3fcbuehh3bs2 a0) { return gm_f_assign_op_0s1u8tb(&a0); }
inline __attribute__((aligned(4))) uint8_t gm_f_binding_ahead_cjedtav(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_binding_ahead_cjedtav F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 618u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    uint8_t gm_l3;
    void * t5 = gm_l0;
    uint8_t t6 = gm_f_nth_is_name_oqhoobd(t5, ((uint64_t)0ULL));
    uint8_t t7 = (uint8_t)!t6;
    if (t7) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        void * t8 = gm_l0;
        gm_t3fcbuehh3bs2 t9;
        gm_f_nth_c0r2nvs((void *)&t9, t8, ((uint64_t)1ULL));
        gm_t9qkh0rsooc8d t10;
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)54ULL));
        gm_t9qkh0rsooc8d t11;
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)55ULL));
        gm_t9qkh0rsooc8d t12;
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)56ULL));
        gm_t3fcbuehh3bs2 t13;
        GM_ST(uint8_t, (uint8_t *)&t13 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t13 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t13 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t13 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t13 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t13 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t13 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t13 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t13 + 8), t10);
        gm_t3fcbuehh3bs2 t14;
        GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t14 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t14 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t14 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t14 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t14 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t14 + 8), t11);
        gm_t3fcbuehh3bs2 t15;
        GM_ST(uint8_t, (uint8_t *)&t15 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t15 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t15 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t15 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t15 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t15 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t15 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t15 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15 + 8), t12);
        gm_t41cj6gvba3r8 t16;
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t16 + 0), t13);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t16 + 32), t14);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t16 + 64), t15);
        uint8_t t17 = 0;
        if (gm_eqt7ftn1841u(((uint8_t *)&t16) + 0, ((uint8_t *)&t9))) t17 = 1;
        if (gm_eqt7ftn1841u(((uint8_t *)&t16) + 32, ((uint8_t *)&t9))) t17 = 1;
        if (gm_eqt7ftn1841u(((uint8_t *)&t16) + 64, ((uint8_t *)&t9))) t17 = 1;
        uint8_t t18 = (uint8_t)(t17);
        if (t18) {
            F.ret = ((uint8_t)1);
            goto gm_fret;
        }
    }
    void * t19 = gm_l0;
    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t19) + 216));
    if (t20) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t21 = gm_l0;
        gm_t9qkh0rsooc8d t22;
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)57ULL));
        uint8_t t23 = gm_f_nth_is_3fgqmcb(t21, ((uint64_t)1ULL), t22);
        uint8_t t24 = (uint8_t)!t23;
        gm_l2 = t24;
    }
    uint8_t t25 = gm_l2;
    if (t25) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            void * t26 = gm_l0;
            uint64_t t27 = gm_l1;
            uint8_t t28 = gm_f_nth_is_name_oqhoobd(t26, t27);
            if (!t28) {
                goto gm_lb1;
            }
            void * t29 = gm_l0;
            uint64_t t30 = gm_l1;
            uint64_t r31; bool o32 = __builtin_add_overflow(t30, ((uint64_t)1ULL), &r31);
            if (o32) gm_trap("integer overflow in `+`", gm_srcp33bek143l58, 153, 41);
            uint64_t t33 = r31;
            gm_t9qkh0rsooc8d t34;
            GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)57ULL));
            uint8_t t35 = gm_f_nth_is_3fgqmcb(t29, t33, t34);
            if (!t35) {
                goto gm_lb1;
            }
            {
                uint64_t t36 = gm_l1;
                uint64_t r37; bool o38 = __builtin_add_overflow(t36, ((uint64_t)2ULL), &r37);
                if (o38) gm_trap("integer overflow in `+`", gm_srcp33bek143l58, 153, 58);
                uint64_t t39 = r37;
                gm_l1 = t39;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t40 = gm_l0;
    uint64_t t41 = gm_l1;
    uint8_t t42 = gm_f_nth_is_name_oqhoobd(t40, t41);
    if (t42) {
        void * t43 = gm_l0;
        uint64_t t44 = gm_l1;
        uint64_t r45; bool o46 = __builtin_add_overflow(t44, ((uint64_t)1ULL), &r45);
        if (o46) gm_trap("integer overflow in `+`", gm_srcp33bek143l58, 154, 39);
        uint64_t t47 = r45;
        gm_t3fcbuehh3bs2 t48;
        gm_f_nth_c0r2nvs((void *)&t48, t43, t47);
        gm_t9qkh0rsooc8d t49;
        GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)54ULL));
        gm_t9qkh0rsooc8d t50;
        GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)55ULL));
        gm_t9qkh0rsooc8d t51;
        GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)56ULL));
        gm_t3fcbuehh3bs2 t52;
        GM_ST(uint8_t, (uint8_t *)&t52 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t52 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t52 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t52 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t52 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t52 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t52 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t52 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 8), t49);
        gm_t3fcbuehh3bs2 t53;
        GM_ST(uint8_t, (uint8_t *)&t53 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t53 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t53 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t53 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t53 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t53 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t53 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t53 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t53 + 8), t50);
        gm_t3fcbuehh3bs2 t54;
        GM_ST(uint8_t, (uint8_t *)&t54 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t54 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t54 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t54 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t54 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t54 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t54 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t54 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t54 + 8), t51);
        gm_t41cj6gvba3r8 t55;
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t55 + 0), t52);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t55 + 32), t53);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t55 + 64), t54);
        uint8_t t56 = 0;
        if (gm_eqt7ftn1841u(((uint8_t *)&t55) + 0, ((uint8_t *)&t48))) t56 = 1;
        if (gm_eqt7ftn1841u(((uint8_t *)&t55) + 32, ((uint8_t *)&t48))) t56 = 1;
        if (gm_eqt7ftn1841u(((uint8_t *)&t55) + 64, ((uint8_t *)&t48))) t56 = 1;
        uint8_t t57 = (uint8_t)(t56);
        gm_l3 = t57;
    } else {
        gm_l3 = ((uint8_t)0);
    }
    uint8_t t58 = gm_l3;
    F.ret = t58;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_fn_2gilrjj(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_2gilrjj F;
    GM_STACK_CHECK(&F, 155u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t1tajo3o764rd gm_l1;
    {
        void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_cond_part_5vg3hu1 *)((&F.h)->up))->l0));
        gm_f_parse_pattern_mggn9o4((void *)&gm_l1, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
    if (t3) {
    } else {
        memset(&(*(gm_t1tajo3o764rd *)gm_out), 0, sizeof (*(gm_t1tajo3o764rd *)gm_out));
        ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l0), (((uint8_t *)&gm_l1) + 8), 64);
    }
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_cond_part_5vg3hu1 *)((&F.h)->up))->l0));
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)55ULL));
    uint8_t t6 = gm_f_at_54906rm(t4, t5);
    if (t6) {
        gm_t473rhe80jeqp t7 = GM_LD(gm_t473rhe80jeqp, ((uint8_t *)&F.l0));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out))[0] = 0;
        GM_ST(gm_t473rhe80jeqp, ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 8), t7);
        goto gm_fdone;
    }
    {
        memset(&(*(gm_t1tajo3o764rd *)gm_out), 0, sizeof (*(gm_t1tajo3o764rd *)gm_out));
        ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_fn_3cgmi89(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_3cgmi89 F;
    GM_STACK_CHECK(&F, 244u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t1tajo3o764rd gm_l1;
    uint8_t gm_l2;
    uint8_t gm_l3;
    {
        void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_let_else_e2n01r7 *)((&F.h)->up))->l0));
        gm_f_parse_pattern_mggn9o4((void *)&gm_l1, (void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t8 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
    if (t8) {
    } else {
        memset(&(*(gm_t1tajo3o764rd *)gm_out), 0, sizeof (*(gm_t1tajo3o764rd *)gm_out));
        ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l0), (((uint8_t *)&gm_l1) + 8), 64);
    }
    {
        {
            void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_let_else_e2n01r7 *)((&F.h)->up))->l0));
            gm_t9qkh0rsooc8d t10;
            GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)55ULL));
            uint8_t t11 = gm_f_at_54906rm(t9, t10);
            if (!t11) {
                goto gm_lb2;
            }
            {
                {
                    uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)&F.l0) + 8) + 0));
                    uint8_t t13 = (uint8_t)(t12 == ((uint8_t)1ULL));
                    if (!t13) {
                        goto gm_lb4;
                    }
                    gm_l3 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l3 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 117, 36);
            }
gm_lb3:;
            uint8_t t14 = gm_l3;
            if (t14) {
                gm_l2 = ((uint8_t)1);
            } else {
                uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)&F.l0) + 8) + 0));
                uint8_t t16 = (uint8_t)((t15 == ((uint8_t)0ULL)));
                gm_tjh3d0vamiv89 t17 = GM_LD(gm_tjh3d0vamiv89, (((uint8_t *)&F.l0) + 8));
                gm_tjh3d0vamiv89 t18;
                memset(&t18, 0, sizeof t18);
                GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)0ULL));
                gm_l2 = t16;
            }
            uint8_t t19 = gm_l2;
            uint8_t t20 = (uint8_t)!t19;
            if (!t20) {
                goto gm_lb2;
            }
            {
                gm_t473rhe80jeqp t21 = GM_LD(gm_t473rhe80jeqp, ((uint8_t *)&F.l0));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out))[0] = 0;
                GM_ST(gm_t473rhe80jeqp, ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 8), t21);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        memset(&(*(gm_t1tajo3o764rd *)gm_out), 0, sizeof (*(gm_t1tajo3o764rd *)gm_out));
        ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_fn_cv976v8(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_cv976v8 F;
    uint32_t gm_l0; /* start */
    gm_tl874t2atnlh3 gm_l2; /* at */
    GM_STACK_CHECK(&F, 676u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tp2ggrdijaa14 gm_l3;
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_block_body_1juv37t *)((&F.h)->up))->l0));
    uint32_t t5 = gm_f_lo_fp82gt4(t4);
    gm_l0 = t5;
    {
        {
            {
                void * t6 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_block_body_1juv37t *)((&F.h)->up))->l0));
                gm_f_parse_stmt_40aalpm((void *)&gm_l3, (void *)NULL, cx, NULL, t6);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l1), (((uint8_t *)&gm_l3) + 8), 144);
            }
            {
                void * t8 = (void *)((uint8_t *)&((struct gm_fr_parse_block_body_1juv37t *)((&F.h)->up))->l2);
                gm_b0_1 t9 = gm_f_push_d6c76ud((void *)NULL, cx, NULL, t8, &(*(gm_te4hbpnf5nka0 *)((uint8_t *)&F.l1)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t10 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_block_body_1juv37t *)((&F.h)->up))->l0));
            gm_b16_8 t11;
            GM_ST(void *, (uint8_t *)&t11, (void *)(gm_shs874j97ior1));
            GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(13));
            gm_b0_1 t12 = gm_f_expect_terminator_f7kp9sk((void *)NULL, cx, NULL, t10, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        void * t13 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_block_body_1juv37t *)((&F.h)->up))->l0));
        gm_f_recover_to_stmt_end_freq9f3(t13);
        void * t14 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_block_body_1juv37t *)((&F.h)->up))->l0));
        uint32_t t15 = gm_l0;
        gm_tl874t2atnlh3 t16 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t14, t15));
        gm_l2 = t16;
        {
            void * t17 = (void *)((uint8_t *)&((struct gm_fr_parse_block_body_1juv37t *)((&F.h)->up))->l2);
            void * t18 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_block_body_1juv37t *)((&F.h)->up))->l0));
            uint32_t t19 = gm_f_next_id_a7upaf4(t18);
            void * t20 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_block_body_1juv37t *)((&F.h)->up))->l0));
            gm_tl874t2atnlh3 t21 = gm_l2;
            gm_tjvju1g01nmsh t22;
            gm_f_error_expr_dhdi86k((void *)&t22, t20, GM_CONV(gm_cseahvg8v7p0vs, t21));
            void * t23 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tl874t2atnlh3 t24 = gm_l2;
            gm_tlkcd2an9gatb t25;
            memset(&t25, 0, sizeof t25);
            GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)2ULL));
            GM_ST(void *, ((uint8_t *)&t25 + 8), t23);
            gm_te4hbpnf5nka0 t26;
            GM_ST(uint32_t, (uint8_t *)&t26 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t26 + 140, 0);
            GM_ST(uint32_t, ((uint8_t *)&t26 + 0), t19);
            GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&t26 + 8), t25);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t26 + 128), t24);
            gm_b0_1 t27 = gm_f_push_d6c76ud((void *)NULL, cx, NULL, t17, &t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
gm_lb1:;
    gm_t9qkh0rsooc8d t28;
    ((uint8_t *)&t28)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t28 + 1), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_fn_pehop12(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_pehop12 F;
    GM_STACK_CHECK(&F, 221u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tad5e93bv0e6n gm_l1;
    gm_tjqj6atpbrqje gm_l2;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_arms_24fl9da *)((&F.h)->up))->l0));
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 216));
    if (t3) {
        {
            void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_arms_24fl9da *)((&F.h)->up))->l0));
            gm_f_parse_arm_revised_ndkgrfu((void *)&gm_l1, (void *)NULL, cx, NULL, t4);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
        if (t5) {
        } else {
            gm_t9qkh0rsooc8d t6;
            ((uint8_t *)&t6)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&t6 + 1), GM_ZERO(gm_b0_1));
            F.ret = t6;
            goto gm_fret;
        }
        {
            memmove(((uint8_t *)&F.l0), (((uint8_t *)&gm_l1) + 8), 56);
        }
        {
            void * t7 = (void *)((uint8_t *)&((struct gm_fr_parse_arms_24fl9da *)((&F.h)->up))->l1);
            gm_b0_1 t8 = gm_f_push_bpovr2k((void *)NULL, cx, NULL, t7, &(*(gm_tndsf0a4f4lj0 *)((uint8_t *)&F.l0)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_arms_24fl9da *)((&F.h)->up))->l0));
        gm_t9qkh0rsooc8d t10;
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)57ULL));
        gm_taari1s0m51a7 t11;
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t11), t10);
        ((uint8_t *)&t11)[1] = 1;
        uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 48));
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_sj486prdcn2go));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(13));
        gm_b0_1 t14 = gm_f_end_member_14ofua7((void *)NULL, cx, NULL, t9, t11, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9qkh0rsooc8d t15;
        ((uint8_t *)&t15)[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&t15 + 1), GM_ZERO(gm_b0_1));
        F.ret = t15;
        goto gm_fret;
    }
    {
        void * t16 = (void *)((uint8_t *)&((struct gm_fr_parse_arms_24fl9da *)((&F.h)->up))->l1);
        void * t17 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_arms_24fl9da *)((&F.h)->up))->l0));
        gm_f_parse_arm_h86all4((void *)&gm_l2, (void *)NULL, cx, NULL, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t18 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
        if (t18) {
        } else {
            gm_t9qkh0rsooc8d t19;
            ((uint8_t *)&t19)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&t19 + 1), GM_ZERO(gm_b0_1));
            F.ret = t19;
            goto gm_fret;
        }
        gm_b0_1 t20 = gm_f_push_bpovr2k((void *)NULL, cx, NULL, t16, &(*(gm_tndsf0a4f4lj0 *)(((uint8_t *)&gm_l2) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t21 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_arms_24fl9da *)((&F.h)->up))->l0));
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(gm_sj486prdcn2go));
    GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(13));
    gm_b0_1 t23 = gm_f_expect_terminator_f7kp9sk((void *)NULL, cx, NULL, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t9qkh0rsooc8d t24;
    ((uint8_t *)&t24)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t24 + 1), GM_ZERO(gm_b0_1));
    F.ret = t24;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_flat_tuple_bv2583m(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_flat_tuple_bv2583m F;
    gm_b16_8 gm_l1; /* args */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 229u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    {
        {
            uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)10ULL));
            if (!t16) {
                goto gm_lb2;
            }
            gm_b16_8 t17 = GM_LD(gm_b16_8, ((((uint8_t *)a0) + 8) + 8));
            gm_l1 = t17;
            gm_b16_8 t18 = gm_l1;
            gm_l2 = t18;
            gm_l3 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t19 = gm_l3;
                    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint8_t t21 = (t19 < t20);
                    if (!t21) {
                        goto gm_lb3;
                    }
                    {
                        void * t22 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t24 = gm_l3;
                        {
                            {
                                memmove(((uint8_t *)&F.l4), (((uint8_t *)t22) + (uintptr_t)t24 * 120), 120);
                                {
                                    {
                                        uint8_t t25 = (uint8_t)((((uint8_t *)&F.l4))[32] != 0);
                                        if (t25) {
                                            goto gm_lb9;
                                        }
                                        gm_l7 = ((uint8_t)0);
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        gm_l7 = ((uint8_t)1);
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 142, 12);
                                }
gm_lb8:;
                                uint8_t t26 = gm_l7;
                                if (t26) {
                                    gm_l6 = ((uint8_t)1);
                                } else {
                                    {
                                        {
                                            uint8_t t27 = GM_LD(uint8_t, (((((uint8_t *)&F.l4) + 40) + 8) + 0));
                                            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)1ULL));
                                            if (!t28) {
                                                goto gm_lb12;
                                            }
                                            gm_l9 = ((uint8_t)1);
                                            goto gm_lb11;
                                        }
gm_lb12:;
                                        {
                                            gm_l9 = ((uint8_t)0);
                                            goto gm_lb11;
                                        }
gm_lb13:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 142, 39);
                                    }
gm_lb11:;
                                    uint8_t t29 = gm_l9;
                                    if (t29) {
                                        gm_l8 = ((uint8_t)1);
                                    } else {
                                        uint8_t t30 = GM_LD(uint8_t, (((((uint8_t *)&F.l4) + 40) + 8) + 0));
                                        uint8_t t31 = (uint8_t)((t30 == ((uint8_t)0ULL)));
                                        gm_tjh3d0vamiv89 t32 = GM_LD(gm_tjh3d0vamiv89, ((((uint8_t *)&F.l4) + 40) + 8));
                                        gm_tjh3d0vamiv89 t33;
                                        memset(&t33, 0, sizeof t33);
                                        GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)0ULL));
                                        gm_l8 = t31;
                                    }
                                    uint8_t t34 = gm_l8;
                                    uint8_t t35 = (uint8_t)!t34;
                                    gm_l6 = t35;
                                }
                                uint8_t t36 = gm_l6;
                                if (t36) {
                                    F.ret = ((uint8_t)0);
                                    goto gm_fret;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 141, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t37 = gm_l3;
                    uint64_t r38; bool o39 = __builtin_add_overflow(t37, ((uint64_t)1ULL), &r38);
                    uint64_t t40 = r38;
                    gm_l3 = t40;
                }
            }
gm_lb3:;
            F.ret = ((uint8_t)1);
            goto gm_fret;
            gm_l5 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l5 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t41 = gm_l5;
    F.ret = t41;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_is_flat_tuple_bv2583m_c(gm_t473rhe80jeqp a0) { return gm_f_is_flat_tuple_bv2583m(&a0); }
inline __attribute__((aligned(4))) void gm_f_parse_arm_h86all4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_arm_h86all4 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    void * gm_l3; /* guard */
    GM_STACK_CHECK(&F, 895u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t1tajo3o764rd gm_l5;
    gm_t1tajo3o764rd gm_l6;
    gm_tghfakulimdv5 gm_l7;
    gm_t0u0j6voh3loe gm_l8;
    gm_tghfakulimdv5 gm_l9;
    gm_tghfakulimdv5 gm_l10;
    uint8_t gm_l11;
    gm_t6k157sild47t gm_l12;
    void * t8 = gm_l0;
    uint32_t t9 = gm_f_lo_fp82gt4(t8);
    gm_l1 = t9;
    {
        gm_trqfvmjtt4sij t10;
        gm_f_list_jfj8aoh((void *)&t10, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t10;
    }
    {
        void * t11 = (void *)((uint8_t *)&F.l2);
        void * t12 = gm_l0;
        gm_f_parse_pattern_mggn9o4((void *)&gm_l5, (void *)NULL, cx, NULL, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
        if (t13) {
        } else {
            memset(&(*(gm_tjqj6atpbrqje *)gm_out), 0, sizeof (*(gm_tjqj6atpbrqje *)gm_out));
            ((uint8_t *)&(*(gm_tjqj6atpbrqje *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tjqj6atpbrqje *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_b0_1 t14 = gm_f_push_nnonkr8((void *)NULL, cx, NULL, t11, &(*(gm_t473rhe80jeqp *)(((uint8_t *)&gm_l5) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t15 = gm_l0;
            gm_t9qkh0rsooc8d t16;
            GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)57ULL));
            uint8_t t17 = gm_f_eat_qmock9g(t15, t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = (void *)((uint8_t *)&F.l2);
                void * t19 = gm_l0;
                gm_f_parse_pattern_mggn9o4((void *)&gm_l6, (void *)NULL, cx, NULL, t19);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t20 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
                if (t20) {
                } else {
                    memset(&(*(gm_tjqj6atpbrqje *)gm_out), 0, sizeof (*(gm_tjqj6atpbrqje *)gm_out));
                    ((uint8_t *)&(*(gm_tjqj6atpbrqje *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tjqj6atpbrqje *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                gm_b0_1 t21 = gm_f_push_nnonkr8((void *)NULL, cx, NULL, t18, &(*(gm_t473rhe80jeqp *)(((uint8_t *)&gm_l6) + 8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    gm_l3 = ((void *)0);
    void * t22 = gm_l0;
    gm_t9qkh0rsooc8d t23;
    GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)13ULL));
    uint8_t t24 = gm_f_eat_kw_tvv0v3e(t22, t23);
    if (t24) {
        {
            void * t25 = gm_l0;
            gm_f_parse_expr_bkb2n6e((void *)&gm_l7, (void *)NULL, cx, NULL, t25);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t26 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
        if (t26) {
        } else {
            memset(&(*(gm_tjqj6atpbrqje *)gm_out), 0, sizeof (*(gm_tjqj6atpbrqje *)gm_out));
            ((uint8_t *)&(*(gm_tjqj6atpbrqje *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tjqj6atpbrqje *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t27 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l7) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t27;
        }
    }
    void * t28 = gm_l0;
    gm_b16_8 t29;
    GM_ST(void *, (uint8_t *)&t29, (void *)(gm_scnb11g2ghrd0));
    GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(34));
    gm_t9qkh0rsooc8d t30;
    GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)60ULL));
    gm_t0u0j6voh3loe t31 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t28, t30, t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t31;
    uint8_t t32 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t32) {
    } else {
        memset(&(*(gm_tjqj6atpbrqje *)gm_out), 0, sizeof (*(gm_tjqj6atpbrqje *)gm_out));
        ((uint8_t *)&(*(gm_tjqj6atpbrqje *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tjqj6atpbrqje *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t33 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l8) + 4));
    void * t34 = gm_l0;
    gm_t9qkh0rsooc8d t35;
    GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)66ULL));
    uint8_t t36 = gm_f_at_54906rm(t34, t35);
    if (t36) {
        void * t37 = gm_l0;
        gm_f_parse_block_expr_0j6b78q((void *)&gm_l9, (void *)NULL, cx, NULL, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t38 = gm_l0;
        gm_f_parse_expr_bkb2n6e((void *)&gm_l9, (void *)NULL, cx, NULL, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&gm_l10), ((uint8_t *)&gm_l9), 104);
    }
    uint8_t t39 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
    if (t39) {
    } else {
        memset(&(*(gm_tjqj6atpbrqje *)gm_out), 0, sizeof (*(gm_tjqj6atpbrqje *)gm_out));
        ((uint8_t *)&(*(gm_tjqj6atpbrqje *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tjqj6atpbrqje *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l10) + 8), 96);
    }
    {
        void * t40 = gm_l0;
        gm_t3fcbuehh3bs2 t41;
        gm_f_kind_k239kpg((void *)&t41, t40);
        gm_t6k157sild47t t42 = gm_f_assign_op_0s1u8tb(&t41);
        gm_l12 = t42;
    }
    {
        {
            uint8_t t43 = (uint8_t)((((uint8_t *)&gm_l12))[3] != 0);
            if (t43) {
                goto gm_lb5;
            }
            gm_l11 = ((uint8_t)0);
            goto gm_lb4;
        }
gm_lb5:;
        {
            gm_l11 = ((uint8_t)1);
            goto gm_lb4;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 474, 8);
    }
gm_lb4:;
    uint8_t t44 = gm_l11;
    if (t44) {
        void * t45 = gm_l0;
        void * t46 = gm_l0;
        gm_tl874t2atnlh3 t47 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t46));
        gm_b16_8 t48;
        GM_ST(void *, (uint8_t *)&t48, (void *)(gm_sp69n8gsguhfh));
        GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(76));
        gm_b0_1 t49 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t45, t47, t48);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memset(&(*(gm_tjqj6atpbrqje *)gm_out), 0, sizeof (*(gm_tjqj6atpbrqje *)gm_out));
        ((uint8_t *)&(*(gm_tjqj6atpbrqje *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tjqj6atpbrqje *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        void * t51 = gm_l3;
        void * t52 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l4)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t53 = gm_l0;
        uint32_t t54 = gm_l1;
        gm_tl874t2atnlh3 t55 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t53, t54));
        gm_tndsf0a4f4lj0 t56;
        GM_ST(uint32_t, (uint8_t *)&t56 + 44, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 0), t50);
        GM_ST(void *, ((uint8_t *)&t56 + 16), t51);
        GM_ST(void *, ((uint8_t *)&t56 + 24), t52);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t56 + 32), t55);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tjqj6atpbrqje *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tjqj6atpbrqje *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tjqj6atpbrqje *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tjqj6atpbrqje *)gm_out))[0] = 0;
        GM_ST(gm_tndsf0a4f4lj0, ((uint8_t *)&(*(gm_tjqj6atpbrqje *)gm_out) + 8), t56);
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_parse_arms_24fl9da(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_binding_ojaae7v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_binding_ojaae7v F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    void * gm_l3; /* ty */
    gm_t9qkh0rsooc8d gm_l4; /* kind */
    uint8_t gm_l5; /* typed_const */
    void * gm_l6; /* init */
    void * gm_l7; /* t */
    GM_STACK_CHECK(&F, 876u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4jn8fl3lmk5k gm_l8;
    gm_t4jn8fl3lmk5k gm_l9;
    gm_tghfakulimdv5 gm_l10;
    gm_tghfakulimdv5 gm_l11;
    uint8_t gm_l12;
    void * t14 = gm_l0;
    uint32_t t15 = gm_f_lo_fp82gt4(t14);
    gm_l1 = t15;
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_mho6jfm((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t16;
    }
    {
        void * t17 = (void *)((uint8_t *)&F.l2);
        void * t18 = gm_l0;
        gm_b16_8 t19;
        GM_ST(void *, (uint8_t *)&t19, (void *)(gm_s1pvh8pfrs3ir));
        GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(6));
        gm_f_parse_name_figjvbe((void *)&gm_l8, (void *)NULL, cx, NULL, t18, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t20 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
        if (t20) {
        } else {
            memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
            ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_b0_1 t21 = gm_f_push_s5rtia7((void *)NULL, cx, NULL, t17, &(*(gm_t08olq97rscn3 *)(((uint8_t *)&gm_l8) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t22 = gm_l0;
            gm_t9qkh0rsooc8d t23;
            GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)57ULL));
            uint8_t t24 = gm_f_eat_qmock9g(t22, t23);
            if (!t24) {
                goto gm_lb1;
            }
            {
                void * t25 = (void *)((uint8_t *)&F.l2);
                void * t26 = gm_l0;
                gm_b16_8 t27;
                GM_ST(void *, (uint8_t *)&t27, (void *)(gm_s1pvh8pfrs3ir));
                GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(6));
                gm_f_parse_name_figjvbe((void *)&gm_l9, (void *)NULL, cx, NULL, t26, t27);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t28 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                if (t28) {
                } else {
                    memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
                    ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                gm_b0_1 t29 = gm_f_push_s5rtia7((void *)NULL, cx, NULL, t25, &(*(gm_t08olq97rscn3 *)(((uint8_t *)&gm_l9) + 8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    gm_l3 = ((void *)0);
    gm_t9qkh0rsooc8d t30;
    GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)0ULL));
    gm_l4 = t30;
    gm_l5 = ((uint8_t)0);
    void * t31 = gm_l0;
    gm_t9qkh0rsooc8d t32;
    GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)54ULL));
    uint8_t t33 = gm_f_eat_qmock9g(t31, t32);
    if (t33) {
        gm_t9qkh0rsooc8d t34;
        GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)0ULL));
        gm_l4 = t34;
    } else {
        void * t35 = gm_l0;
        gm_t9qkh0rsooc8d t36;
        GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)55ULL));
        uint8_t t37 = gm_f_eat_qmock9g(t35, t36);
        if (t37) {
            gm_t9qkh0rsooc8d t38;
            GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)1ULL));
            gm_l4 = t38;
        } else {
            void * t39 = gm_l0;
            gm_t9qkh0rsooc8d t40;
            GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)56ULL));
            uint8_t t41 = gm_f_eat_qmock9g(t39, t40);
            if (t41) {
                {
                    void * t42 = gm_l0;
                    gm_f_parse_type_2m93dtq((void *)&gm_l10, (void *)NULL, cx, NULL, t42);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t43 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                if (t43) {
                } else {
                    memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
                    ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    void * t44 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l10) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l3 = t44;
                }
                void * t45 = gm_l0;
                gm_t9qkh0rsooc8d t46;
                GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)56ULL));
                uint8_t t47 = gm_f_eat_qmock9g(t45, t46);
                if (t47) {
                    gm_t9qkh0rsooc8d t48;
                    GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)0ULL));
                    gm_l4 = t48;
                    gm_l5 = ((uint8_t)1);
                } else {
                    void * t49 = gm_l0;
                    gm_t9qkh0rsooc8d t50;
                    GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)22ULL));
                    uint8_t t51 = gm_f_eat_qmock9g(t49, t50);
                    if (t51) {
                        gm_t9qkh0rsooc8d t52;
                        GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)1ULL));
                        gm_l4 = t52;
                    } else {
                        void * t53 = gm_l0;
                        gm_b16_8 t54;
                        GM_ST(void *, (uint8_t *)&t54, (void *)(gm_sp796mgrgp4mj));
                        GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(44));
                        gm_b0_1 t55 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t53, t54);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
                        ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                }
            } else {
                void * t56 = gm_l0;
                gm_b16_8 t57;
                GM_ST(void *, (uint8_t *)&t57, (void *)(gm_sk2sae8qmnmbb));
                GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(30));
                gm_b0_1 t58 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t56, t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
                ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
        }
    }
    {
        void * t59 = gm_l0;
        uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
        gm_f_parse_rhs_9susfpi((void *)&gm_l11, (void *)NULL, cx, NULL, t59, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t61 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t61) {
    } else {
        memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
        ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t62 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l11) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t62;
    }
    {
        {
            void * t63 = gm_l0;
            uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)t63) + 216));
            if (!t64) {
                goto gm_lb5;
            }
            gm_t9qkh0rsooc8d t65 = gm_l4;
            uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&t65) + 0));
            uint8_t t67 = (uint8_t)((t66 == ((uint8_t)0ULL)));
            if (!t67) {
                goto gm_lb5;
            }
            gm_t9qkh0rsooc8d t68;
            GM_ST(uint8_t, ((uint8_t *)&t68 + 0), ((uint8_t)0ULL));
            {
                {
                    uint8_t t69 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
                    if (t69) {
                        goto gm_lb7;
                    }
                    gm_l12 = ((uint8_t)1);
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    gm_l12 = ((uint8_t)0);
                    goto gm_lb6;
                }
gm_lb8:;
                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 184, 41);
            }
gm_lb6:;
            uint8_t t70 = gm_l12;
            if (!t70) {
                goto gm_lb5;
            }
            void * t71 = gm_l6;
            void * t72 = gm_f_generic_type_function_r93le2n((void *)NULL, cx, NULL, t71);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t72;
            goto gm_lb4;
        }
gm_lb5:;
    }
gm_lb4:;
    {
        {
            uint8_t t73 = gm_l5;
            if (!t73) {
                goto gm_lb10;
            }
            void * t74 = gm_l0;
            uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)t74) + 216));
            uint8_t t76 = (uint8_t)!t75;
            if (!t76) {
                goto gm_lb10;
            }
            {
                {
                    uint8_t t77 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
                    if (!t77) {
                        goto gm_lb12;
                    }
                    void * t78 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    gm_l7 = t78;
                    void * t79 = gm_l0;
                    void * t80 = GM_LD(void *, ((uint8_t *)&F.l2));
                    uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                    uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                    uint64_t r83; bool o84 = __builtin_sub_overflow(t82, ((uint64_t)1ULL), &r83);
                    if (o84) gm_trap("integer overflow in `-`", gm_srcp33bek143l58, 186, 50);
                    uint64_t t85 = r83;
                    if ((uintptr_t)t85 >= (uintptr_t)(t81)) gm_trap_index((uintptr_t)t85, t81, gm_srcp33bek143l58, 186, 44);
                    gm_tl874t2atnlh3 t86 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t80) + (uintptr_t)t85 * 32) + 16));
                    void * t87 = gm_l7;
                    gm_tl874t2atnlh3 t88 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t87) + 80));
                    void * t89 = gm_l6;
                    gm_tl874t2atnlh3 t90 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t89) + 80));
                    gm_b0_1 t91 = gm_f_report_typed_const_2a0dvl9((void *)NULL, cx, NULL, t79, t86, t88, t90);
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
    }
gm_lb9:;
    {
        void * t92 = gm_l0;
        uint32_t t93 = gm_f_next_id_a7upaf4(t92);
        gm_b16_8 t94 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        void * t95 = gm_l3;
        gm_t9qkh0rsooc8d t96 = gm_l4;
        void * t97 = gm_l6;
        void * t98 = gm_l0;
        uint32_t t99 = gm_l1;
        gm_tl874t2atnlh3 t100 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t98, t99));
        gm_tv2uf4leil5hq t101;
        GM_ST(uint32_t, (uint8_t *)&t101 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t101 + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&t101 + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&t101 + 36, 0);
        GM_ST(uint32_t, (uint8_t *)&t101 + 60, 0);
        GM_ST(uint32_t, ((uint8_t *)&t101 + 0), t93);
        GM_ST(gm_b16_8, ((uint8_t *)&t101 + 8), t94);
        GM_ST(void *, ((uint8_t *)&t101 + 24), t95);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t101 + 32), t96);
        GM_ST(void *, ((uint8_t *)&t101 + 40), t97);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t101 + 48), t100);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 0;
        GM_ST(gm_tv2uf4leil5hq, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), t101);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_block_body_1juv37t(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_block_body_1juv37t F;
    gm_b16_8 gm_l1; /* elems */
    GM_STACK_CHECK(&F, 237u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    void * t2 = F.l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 216));
    if (t3) {
        void * t4 = F.l0;
        gm_t9qkh0rsooc8d t5;
        GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)67ULL));
        gm_b16_8 t6 = gm_f_parse_seq_until_4te5n7g((void *)NULL, cx, NULL, t4, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l1 = t6;
        void * t7 = F.l0;
        gm_t9qkh0rsooc8d t8;
        GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)67ULL));
        uint8_t t9 = gm_f_eat_qmock9g(t7, t8);
        uint8_t t10 = (uint8_t)!t9;
        if (t10) {
            void * t11 = F.l0;
            gm_b16_8 t12;
            GM_ST(void *, (uint8_t *)&t12, (void *)(gm_solmvcv01i5lk));
            GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(22));
            gm_b0_1 t13 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t11, t12);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        gm_b16_8 t14 = gm_l1;
        F.ret = t14;
        goto gm_fret;
    }
    gm_trqfvmjtt4sij t15;
    gm_f_list_ir0h3tc((void *)&t15, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t15;
    void * t16 = F.l0;
    gm_b16_8 t17;
    GM_ST(void *, (uint8_t *)&t17, (void *)(gm_s688e8m4pgcda));
    GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(5));
    gm_closure t18 = ((gm_closure){(void *)gm_f_fn_cv976v8, (void *)&F.h, cx});
    gm_b0_1 t19 = gm_f_members_oq7gs8i((void *)NULL, cx, NULL, t16, t17, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    F.ret = t20;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_parse_block_tpg3f1i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_block_tpg3f1i F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_b16_8 gm_l2; /* stmts */
    GM_STACK_CHECK(&F, 245u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t0u0j6voh3loe gm_l3;
    gm_t9qkh0rsooc8d gm_l4;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l1 = t3;
    void * t4 = gm_l0;
    gm_b16_8 t5;
    GM_ST(void *, (uint8_t *)&t5, (void *)(gm_s5dpb04jti9nb));
    GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(16));
    gm_t9qkh0rsooc8d t6;
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)66ULL));
    gm_t0u0j6voh3loe t7 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t4, t6, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t7;
    uint8_t t8 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t8) {
    } else {
        memset(&(*(gm_toc4mrkn2e7o9 *)gm_out), 0, sizeof (*(gm_toc4mrkn2e7o9 *)gm_out));
        ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t9 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l3) + 4));
    void * t10 = gm_l0;
    gm_t9qkh0rsooc8d t11 = gm_f_enter_5bf793b((void *)NULL, cx, NULL, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t11;
    uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t12) {
    } else {
        memset(&(*(gm_toc4mrkn2e7o9 *)gm_out), 0, sizeof (*(gm_toc4mrkn2e7o9 *)gm_out));
        ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t13 = gm_l0;
    gm_b16_8 t14 = gm_f_parse_block_body_1juv37t((void *)NULL, cx, NULL, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t14;
    void * t15 = gm_l0;
    gm_f_leave_rb20u32(t15);
    {
        void * t16 = gm_l0;
        uint32_t t17 = gm_f_next_id_a7upaf4(t16);
        gm_b16_8 t18 = gm_l2;
        void * t19 = gm_l0;
        uint32_t t20 = gm_l1;
        gm_tl874t2atnlh3 t21 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t19, t20));
        gm_t79rbdv4rafe5 t22;
        GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t22 + 36, 0);
        GM_ST(uint32_t, ((uint8_t *)&t22 + 0), t17);
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 8), t18);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t22 + 24), t21);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out))[0] = 0;
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 8), t22);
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
inline __attribute__((aligned(4))) void gm_f_parse_cond_6sk4htm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_cond_6sk4htm F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    void * gm_l6; /* x */
    void * gm_l7; /* value */
    void * gm_l8; /* e */
    GM_STACK_CHECK(&F, 379u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l9;
    uint8_t gm_l10;
    void * t13 = gm_l0;
    uint32_t t14 = gm_f_lo_fp82gt4(t13);
    gm_l1 = t14;
    {
        gm_trqfvmjtt4sij t15;
        gm_f_list_v5d1o9b((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t15;
    }
    void * t16 = gm_l0;
    void * t17 = (void *)((uint8_t *)&F.l2);
    gm_t9qkh0rsooc8d t18 = gm_f_parse_cond_parts_ohqkl5k((void *)NULL, cx, NULL, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t18;
    uint8_t t19 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t19) {
    } else {
        memset(&(*(gm_t4jn8fl3lmk5k *)gm_out), 0, sizeof (*(gm_t4jn8fl3lmk5k *)gm_out));
        ((uint8_t *)&(*(gm_t4jn8fl3lmk5k *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t4jn8fl3lmk5k *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
    uint8_t t21 = (t20 > ((uint64_t)1ULL));
    if (t21) {
        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_l3 = t22;
        gm_l4 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t23 = gm_l4;
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t25 = (t23 < t24);
                if (!t25) {
                    goto gm_lb1;
                }
                {
                    void * t26 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t28 = gm_l4;
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t26) + (uintptr_t)t28 * 80), 80);
                            {
                                {
                                    uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                    uint8_t t30 = (uint8_t)(t29 == ((uint8_t)1ULL));
                                    if (!t30) {
                                        goto gm_lb7;
                                    }
                                    void * t31 = GM_LD(void *, (((uint8_t *)&F.l5) + 8));
                                    gm_l6 = t31;
                                    void * t32 = gm_l6;
                                    gm_l8 = t32;
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                    uint8_t t34 = (uint8_t)(t33 == ((uint8_t)0ULL));
                                    if (!t34) {
                                        goto gm_lb8;
                                    }
                                    void * t35 = GM_LD(void *, ((((uint8_t *)&F.l5) + 8) + 64));
                                    gm_l7 = t35;
                                    void * t36 = gm_l7;
                                    gm_l8 = t36;
                                    goto gm_lb6;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 265, 18);
                            }
gm_lb6:;
                            void * t37 = gm_l8;
                            {
                                {
                                    uint8_t t38 = GM_LD(uint8_t, ((((uint8_t *)t37) + 8) + 0));
                                    uint8_t t39 = (uint8_t)(t38 == ((uint8_t)13ULL));
                                    if (!t39) {
                                        goto gm_lb10;
                                    }
                                    uint8_t t40 = GM_LD(uint8_t, (((((uint8_t *)t37) + 8) + 8) + 0));
                                    uint8_t t41 = (uint8_t)(t40 == ((uint8_t)21ULL));
                                    if (!t41) {
                                        goto gm_lb10;
                                    }
                                    gm_l10 = ((uint8_t)1);
                                    goto gm_lb9;
                                }
gm_lb10:;
                                {
                                    gm_l10 = ((uint8_t)0);
                                    goto gm_lb9;
                                }
gm_lb11:;
                                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 269, 16);
                            }
gm_lb9:;
                            uint8_t t42 = gm_l10;
                            if (t42) {
                                void * t43 = gm_l0;
                                void * t44 = gm_l8;
                                gm_tl874t2atnlh3 t45 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t44) + 80));
                                gm_b16_8 t46;
                                GM_ST(void *, (uint8_t *)&t46, (void *)(gm_snemlnnsbdb13));
                                GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(45));
                                gm_b0_1 t47 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t43, t45, t46);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 264, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t48 = gm_l4;
                uint64_t r49; bool o50 = __builtin_add_overflow(t48, ((uint64_t)1ULL), &r49);
                uint64_t t51 = r49;
                gm_l4 = t51;
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        void * t53 = gm_l0;
        uint32_t t54 = gm_l1;
        gm_tl874t2atnlh3 t55 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t53, t54));
        gm_t08olq97rscn3 t56;
        GM_ST(uint32_t, (uint8_t *)&t56 + 28, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 0), t52);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t56 + 16), t55);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t4jn8fl3lmk5k *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t4jn8fl3lmk5k *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t4jn8fl3lmk5k *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t4jn8fl3lmk5k *)gm_out))[0] = 0;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t4jn8fl3lmk5k *)gm_out) + 8), t56);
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
inline __attribute__((aligned(4))) void gm_f_parse_cond_part_5vg3hu1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_cond_part_5vg3hu1 F;
    GM_STACK_CHECK(&F, 636u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_tghfakulimdv5 gm_l3;
    gm_tghfakulimdv5 gm_l4;
    {
        memset(&F.l1, 0, sizeof F.l1);
    }
    void * t4 = F.l0;
    uint8_t t5 = gm_f_binds_ahead_e3p74o2(t4);
    if (t5) {
        void * t6 = F.l0;
        gm_closure t7 = ((gm_closure){(void *)gm_f_fn_2gilrjj, (void *)&F.h, cx});
        gm_f_speculate_j6q99ri((void *)&F.l1, (void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t8 = (uint8_t)((((uint8_t *)&F.l1))[64] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((uint8_t *)&F.l1), 64);
            }
            {
                void * t9 = F.l0;
                gm_tm4pc0emhrv1g t10;
                gm_f_bump_q2i40re((void *)&t10, t9);
            }
            {
                void * t11 = F.l0;
                gm_t473rhe80jeqp t12 = GM_LD(gm_t473rhe80jeqp, ((uint8_t *)&F.l2));
                gm_f_parse_expr_bkb2n6e((void *)&gm_l3, (void *)NULL, cx, NULL, t11);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
                if (t13) {
                } else {
                    memset(&(*(gm_t6j5siipijq4i *)gm_out), 0, sizeof (*(gm_t6j5siipijq4i *)gm_out));
                    ((uint8_t *)&(*(gm_t6j5siipijq4i *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t6j5siipijq4i *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                void * t14 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l3) + 8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t3aktd3erfnkj t15;
                GM_ST(gm_t473rhe80jeqp, ((uint8_t *)&t15 + 0), t12);
                GM_ST(void *, ((uint8_t *)&t15 + 64), t14);
                gm_tbt8l7se91k63 t16;
                GM_ST(uint8_t, (uint8_t *)&t16 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t16 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t16 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)0ULL));
                GM_ST(gm_t3aktd3erfnkj, ((uint8_t *)&t16 + 8), t15);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t6j5siipijq4i *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t6j5siipijq4i *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t6j5siipijq4i *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t6j5siipijq4i *)gm_out))[0] = 0;
                GM_ST(gm_tbt8l7se91k63, ((uint8_t *)&(*(gm_t6j5siipijq4i *)gm_out) + 8), t16);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t17 = F.l0;
        gm_f_parse_expr_bkb2n6e((void *)&gm_l4, (void *)NULL, cx, NULL, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t18 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t18) {
    } else {
        memset(&(*(gm_t6j5siipijq4i *)gm_out), 0, sizeof (*(gm_t6j5siipijq4i *)gm_out));
        ((uint8_t *)&(*(gm_t6j5siipijq4i *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t6j5siipijq4i *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t19 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l4) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbt8l7se91k63 t20;
        memset(&t20, 0, sizeof t20);
        GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)1ULL));
        GM_ST(void *, ((uint8_t *)&t20 + 8), t19);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t6j5siipijq4i *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t6j5siipijq4i *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t6j5siipijq4i *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t6j5siipijq4i *)gm_out))[0] = 0;
        GM_ST(gm_tbt8l7se91k63, ((uint8_t *)&(*(gm_t6j5siipijq4i *)gm_out) + 8), t20);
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
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_parse_cond_parts_ohqkl5k(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_parse_cond_parts_ohqkl5k F;
    void * gm_l0; /* p */
    void * gm_l1; /* parts */
    gm_toh0ootodhjue gm_l2; /* old */
    GM_STACK_CHECK(&F, 175u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t6j5siipijq4i gm_l3;
    {
        void * t7 = gm_l0;
        gm_toh0ootodhjue t8;
        GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)1));
        GM_ST(uint8_t, ((uint8_t *)&t8 + 1), ((uint8_t)1));
        GM_ST(uint8_t, ((uint8_t *)&t8 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t9 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t7, GM_CONV(gm_cs3cuou245tr5f, t8)));
        gm_l2 = t9;
        {
            for (;;) {
                if (!((uint8_t)1)) {
                    goto gm_lb2;
                }
                {
                    {
                        void * t10 = gm_l1;
                        void * t11 = gm_l0;
                        gm_f_parse_cond_part_5vg3hu1((void *)&gm_l3, (void *)NULL, cx, NULL, t11);
                        if (gm_unw.kind) {
                            goto gm_ld6_1;
                        }
                        uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
                        if (t12) {
                        } else {
                            gm_t9qkh0rsooc8d t13;
                            ((uint8_t *)&t13)[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&t13 + 1), GM_ZERO(gm_b0_1));
                            F.ret = t13;
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld6_1;
                        }
                        gm_b0_1 t14 = gm_f_push_eb7kbhp((void *)NULL, cx, NULL, t10, &(*(gm_tbt8l7se91k63 *)(((uint8_t *)&gm_l3) + 8)));
                        if (gm_unw.kind) {
                            goto gm_ld6_1;
                        }
                    }
                    void * t15 = gm_l0;
                    gm_t9qkh0rsooc8d t16;
                    GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)0ULL));
                    uint8_t t17 = gm_f_eat_kw_tvv0v3e(t15, t16);
                    uint8_t t18 = (uint8_t)!t17;
                    if (t18) {
                        goto gm_lb2;
                    }
                }
gm_lb4:;
            }
        }
gm_lb2:;
        gm_t9qkh0rsooc8d t19;
        ((uint8_t *)&t19)[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&t19 + 1), GM_ZERO(gm_b0_1));
        F.ret = t19;
        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
        goto gm_ld6_1;
    }
    {
        void * t20 = gm_l0;
        gm_toh0ootodhjue t21 = gm_l2;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t20) + 128), t21);
    }
    goto gm_ls22;
gm_ld6_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t23 = gm_l0;
        gm_toh0ootodhjue t24 = gm_l2;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t23) + 128), t24);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls22:;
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
inline __attribute__((aligned(4))) void gm_f_parse_defer_body_log60it(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_defer_body_log60it F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    GM_STACK_CHECK(&F, 568u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_toc4mrkn2e7o9 gm_l3;
    gm_togpcjmf3fvtg gm_l4;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l1 = t3;
    void * t4 = gm_l0;
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)66ULL));
    uint8_t t6 = gm_f_at_54906rm(t4, t5);
    if (t6) {
        {
            void * t7 = gm_l0;
            gm_f_parse_block_tpg3f1i((void *)&gm_l3, (void *)NULL, cx, NULL, t7);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t8 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
        if (t8) {
        } else {
            memset(&(*(gm_tp2ggrdijaa14 *)gm_out), 0, sizeof (*(gm_tp2ggrdijaa14 *)gm_out));
            ((uint8_t *)&(*(gm_tp2ggrdijaa14 *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tp2ggrdijaa14 *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            gm_t79rbdv4rafe5 t9 = GM_LD(gm_t79rbdv4rafe5, (((uint8_t *)&gm_l3) + 8));
            memset(&F.l2, 0, sizeof F.l2);
            GM_ST(uint8_t, ((uint8_t *)&F.l2 + 0), ((uint8_t)7ULL));
            GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&F.l2 + 8), t9);
        }
    } else {
        {
            void * t10 = gm_l0;
            gm_f_parse_expr_or_assign_btc70ah((void *)&gm_l4, (void *)NULL, cx, NULL, t10);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t11 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
        if (t11) {
        } else {
            memset(&(*(gm_tp2ggrdijaa14 *)gm_out), 0, sizeof (*(gm_tp2ggrdijaa14 *)gm_out));
            ((uint8_t *)&(*(gm_tp2ggrdijaa14 *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tp2ggrdijaa14 *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l4) + 8), 120);
        }
    }
    {
        void * t12 = gm_l0;
        uint32_t t13 = gm_f_next_id_a7upaf4(t12);
        void * t14 = gm_l0;
        uint32_t t15 = gm_l1;
        gm_tlkcd2an9gatb t16 = GM_LD(gm_tlkcd2an9gatb, ((uint8_t *)&F.l2));
        gm_tl874t2atnlh3 t17 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t14, t15));
        gm_te4hbpnf5nka0 t18;
        GM_ST(uint32_t, (uint8_t *)&t18 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t18 + 140, 0);
        GM_ST(uint32_t, ((uint8_t *)&t18 + 0), t13);
        GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&t18 + 8), t16);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t18 + 128), t17);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tp2ggrdijaa14 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tp2ggrdijaa14 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tp2ggrdijaa14 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tp2ggrdijaa14 *)gm_out))[0] = 0;
        GM_ST(gm_te4hbpnf5nka0, ((uint8_t *)&(*(gm_tp2ggrdijaa14 *)gm_out) + 8), t18);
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
inline __attribute__((aligned(4))) void gm_f_parse_expr_or_assign_btc70ah(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_expr_or_assign_btc70ah F;
    void * gm_l0; /* p */
    gm_tjsp7bhdn2e8j gm_l2; /* op */
    void * gm_l3; /* value */
    GM_STACK_CHECK(&F, 904u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tghfakulimdv5 gm_l4;
    gm_tghfakulimdv5 gm_l5;
    gm_t6k157sild47t gm_l6;
    gm_tghfakulimdv5 gm_l7;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_vp1djv1((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t7;
    }
    {
        void * t8 = (void *)((uint8_t *)&F.l1);
        void * t9 = gm_l0;
        gm_f_parse_expr_bkb2n6e((void *)&gm_l4, (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
        if (t10) {
        } else {
            memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
            ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_b0_1 t11 = gm_f_push_d943vgp((void *)NULL, cx, NULL, t8, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l4) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t12 = gm_l0;
            gm_t9qkh0rsooc8d t13;
            GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)57ULL));
            uint8_t t14 = gm_f_eat_qmock9g(t12, t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                void * t15 = (void *)((uint8_t *)&F.l1);
                void * t16 = gm_l0;
                gm_f_parse_expr_bkb2n6e((void *)&gm_l5, (void *)NULL, cx, NULL, t16);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                if (t17) {
                } else {
                    memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                    ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                gm_b0_1 t18 = gm_f_push_d943vgp((void *)NULL, cx, NULL, t15, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l5) + 8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        {
            {
                void * t19 = gm_l0;
                gm_t3fcbuehh3bs2 t20;
                gm_f_kind_k239kpg((void *)&t20, t19);
                gm_t6k157sild47t t21 = gm_f_assign_op_0s1u8tb(&t20);
                gm_l6 = t21;
            }
            uint8_t t22 = (uint8_t)((((uint8_t *)&gm_l6))[3] != 0);
            if (!t22) {
                goto gm_lb5;
            }
            gm_tjsp7bhdn2e8j t23 = GM_LD(gm_tjsp7bhdn2e8j, ((uint8_t *)&gm_l6));
            gm_l2 = t23;
            {
                void * t24 = gm_l0;
                gm_tm4pc0emhrv1g t25;
                gm_f_bump_q2i40re((void *)&t25, t24);
            }
            {
                void * t26 = gm_l0;
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
                gm_f_parse_rhs_9susfpi((void *)&gm_l7, (void *)NULL, cx, NULL, t26, t27);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t28 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
            if (t28) {
            } else {
                memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                void * t29 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l7) + 8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l3 = t29;
            }
            {
                gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
                gm_tjsp7bhdn2e8j t31 = gm_l2;
                void * t32 = gm_l3;
                gm_t4d1qrgh0vnq1 t33;
                GM_ST(uint8_t, (uint8_t *)&t33 + 19, 0);
                GM_ST(uint32_t, (uint8_t *)&t33 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t33 + 0), t30);
                GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t33 + 16), t31);
                GM_ST(void *, ((uint8_t *)&t33 + 24), t32);
                gm_tlkcd2an9gatb t34;
                memset(&t34, 0, sizeof t34);
                GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)1ULL));
                GM_ST(gm_t4d1qrgh0vnq1, ((uint8_t *)&t34 + 8), t33);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
                GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t34);
                goto gm_fdone;
            }
        }
gm_lb5:;
    }
gm_lb4:;
    uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
    uint8_t t36 = (t35 > ((uint64_t)1ULL));
    if (t36) {
        void * t37 = gm_l0;
        gm_b16_8 t38;
        GM_ST(void *, (uint8_t *)&t38, (void *)(gm_stna0ubmss8p6));
        GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(47));
        gm_b0_1 t39 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t37, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
        ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t40 = GM_LD(void *, ((uint8_t *)&F.l1));
        uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t41, gm_srcp33bek143l58, 226, 22);
        void * t42 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)t40) + (uintptr_t)((uint64_t)0ULL) * 96)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tlkcd2an9gatb t43;
        memset(&t43, 0, sizeof t43);
        GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)2ULL));
        GM_ST(void *, ((uint8_t *)&t43 + 8), t42);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
        GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t43);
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
inline __attribute__((aligned(4))) void gm_f_parse_for_q8vk3da(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_parse_for_q8vk3da F;
    void * gm_l0; /* p */
    gm_t08olq97rscn3 gm_l2; /* l */
    uint32_t gm_l3; /* start */
    void * gm_l5; /* iter */
    gm_tl874t2atnlh3 gm_l7; /* whole */
    GM_STACK_CHECK(&F, 1109u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_t1tajo3o764rd gm_l8;
    gm_t1tajo3o764rd gm_l9;
    gm_t0u0j6voh3loe gm_l10;
    gm_tghfakulimdv5 gm_l11;
    gm_toc4mrkn2e7o9 gm_l12;
    {
        {
            uint8_t t7 = (uint8_t)((((uint8_t *)&F.l1))[32] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 32);
            uint32_t t8 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 16) + 4));
            gm_l3 = t8;
            goto gm_lb1;
        }
gm_lb2:;
        void * t9 = gm_l0;
        uint32_t t10 = gm_f_lo_fp82gt4(t9);
        gm_l3 = t10;
    }
gm_lb1:;
    {
        void * t11 = gm_l0;
        gm_tm4pc0emhrv1g t12;
        gm_f_bump_q2i40re((void *)&t12, t11);
    }
    {
        gm_trqfvmjtt4sij t13;
        gm_f_list_jfj8aoh((void *)&t13, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t13;
    }
    {
        void * t14 = (void *)((uint8_t *)&F.l4);
        void * t15 = gm_l0;
        gm_f_parse_pattern_mggn9o4((void *)&gm_l8, (void *)NULL, cx, NULL, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t16 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
        if (t16) {
        } else {
            memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
            ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_b0_1 t17 = gm_f_push_nnonkr8((void *)NULL, cx, NULL, t14, &(*(gm_t473rhe80jeqp *)(((uint8_t *)&gm_l8) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t18 = gm_l0;
            gm_t9qkh0rsooc8d t19;
            GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)57ULL));
            uint8_t t20 = gm_f_eat_qmock9g(t18, t19);
            if (!t20) {
                goto gm_lb3;
            }
            {
                void * t21 = (void *)((uint8_t *)&F.l4);
                void * t22 = gm_l0;
                gm_f_parse_pattern_mggn9o4((void *)&gm_l9, (void *)NULL, cx, NULL, t22);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t23 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                if (t23) {
                } else {
                    memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                    ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                gm_b0_1 t24 = gm_f_push_nnonkr8((void *)NULL, cx, NULL, t21, &(*(gm_t473rhe80jeqp *)(((uint8_t *)&gm_l9) + 8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb5:;
        }
    }
gm_lb3:;
    void * t25 = gm_l0;
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(gm_ssce05hnjd595));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(31));
    gm_t9qkh0rsooc8d t27;
    GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)15ULL));
    gm_t0u0j6voh3loe t28 = gm_f_expect_kw_7kbmp0i((void *)NULL, cx, NULL, t25, t27, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t28;
    uint8_t t29 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
    if (t29) {
    } else {
        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t30 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l10) + 4));
    {
        void * t31 = gm_l0;
        gm_f_parse_head_expr_6sofdhn((void *)&gm_l11, (void *)NULL, cx, NULL, t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t32 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t32) {
    } else {
        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t33 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l11) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t33;
    }
    {
        void * t34 = gm_l0;
        gm_t1s75i08qtptd t35 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_f_parse_labeled_block_s1cpmi0((void *)&gm_l12, (void *)NULL, cx, NULL, t34, &t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t36 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t36) {
    } else {
        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l12) + 8), 40);
    }
    void * t37 = gm_l0;
    uint32_t t38 = gm_l3;
    gm_tl874t2atnlh3 t39 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t37, t38));
    gm_l7 = t39;
    {
        void * t40 = gm_l0;
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        void * t42 = gm_l5;
        gm_tl874t2atnlh3 t43 = gm_l7;
        gm_t1s75i08qtptd t44 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_t79rbdv4rafe5 t45 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l6));
        gm_t0l6vh8eupt26 t46;
        GM_ST(uint32_t, (uint8_t *)&t46 + 116, 0);
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t46 + 0), t44);
        GM_ST(gm_b16_8, ((uint8_t *)&t46 + 40), t41);
        GM_ST(void *, ((uint8_t *)&t46 + 56), t42);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t46 + 64), t45);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t46 + 104), t43);
        void * t47 = gm_f_new_5bcttcf((void *)NULL, cx, NULL, &t46, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k8mabp7dqnl)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t48 = gm_l7;
        gm_tkb7965eurue0 t49;
        memset(&t49, 0, sizeof t49);
        GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)44ULL));
        GM_ST(void *, ((uint8_t *)&t49 + 8), t47);
        gm_tjvju1g01nmsh t50;
        gm_f_mk_expr_53qj7nd((void *)&t50, t40, &t49, GM_CONV(gm_cseahvg8v7p0vs, t48));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 0;
        GM_ST(gm_tjvju1g01nmsh, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), t50);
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
__attribute__((aligned(4))) void gm_f_parse_if_shktfou(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_if_shktfou F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_t08olq97rscn3 gm_l3; /* cond */
    gm_t08olq97rscn3 gm_l5; /* c */
    gm_t08olq97rscn3 gm_l6; /* name */
    gm_tl874t2atnlh3 gm_l7; /* whole */
    GM_STACK_CHECK(&F, 1955u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4jn8fl3lmk5k gm_l8;
    gm_t9qkh0rsooc8d gm_l9;
    gm_toc4mrkn2e7o9 gm_l10;
    gm_t4jn8fl3lmk5k gm_l11;
    gm_t9qkh0rsooc8d gm_l12;
    gm_toc4mrkn2e7o9 gm_l13;
    gm_toc4mrkn2e7o9 gm_l14;
    gm_t4jn8fl3lmk5k gm_l15;
    gm_tghfakulimdv5 gm_l16;
    void * t7 = gm_l0;
    uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)t7) + 216));
    if (t8) {
        void * t9 = gm_l0;
        gm_f_parse_if_revised_2gdqb93((void *)&(*(gm_tghfakulimdv5 *)gm_out), (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    void * t10 = gm_l0;
    uint32_t t11 = gm_f_lo_fp82gt4(t10);
    gm_l1 = t11;
    {
        void * t12 = gm_l0;
        gm_tm4pc0emhrv1g t13;
        gm_f_bump_q2i40re((void *)&t13, t12);
    }
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_taqq58r((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t14;
    }
    {
        void * t15 = gm_l0;
        gm_f_parse_cond_6sk4htm((void *)&gm_l8, (void *)NULL, cx, NULL, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t16 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t16) {
    } else {
        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&gm_l3), (((uint8_t *)&gm_l8) + 8), 32);
    }
    void * t17 = gm_l0;
    gm_t9qkh0rsooc8d t18 = gm_f_reject_assign_after_cond_utj4j69((void *)NULL, cx, NULL, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t18;
    uint8_t t19 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t19) {
    } else {
        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t20 = (void *)((uint8_t *)&F.l2);
        void * t21 = gm_l0;
        gm_t08olq97rscn3 t22 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l3));
        gm_f_parse_block_tpg3f1i((void *)&gm_l10, (void *)NULL, cx, NULL, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t23 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
        if (t23) {
        } else {
            memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
            ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_t79rbdv4rafe5 t24 = GM_LD(gm_t79rbdv4rafe5, (((uint8_t *)&gm_l10) + 8));
        gm_tcuumjkg5eni6 t25;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t25 + 0), t22);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t25 + 32), t24);
        gm_b0_1 t26 = gm_f_push_0ie7e7i((void *)NULL, cx, NULL, t20, &t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memset(&F.l4, 0, sizeof F.l4);
    }
    {
        for (;;) {
            void * t27 = gm_l0;
            gm_t9qkh0rsooc8d t28;
            GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)6ULL));
            uint8_t t29 = gm_f_at_kw_p0r3sr9(t27, t28);
            if (!t29) {
                goto gm_lb1;
            }
            {
                void * t30 = gm_l0;
                gm_t9qkh0rsooc8d t31;
                GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)13ULL));
                uint8_t t32 = gm_f_nth_is_kw_4i9ruj5(t30, ((uint64_t)1ULL), t31);
                if (t32) {
                    {
                        void * t33 = gm_l0;
                        gm_tm4pc0emhrv1g t34;
                        gm_f_bump_q2i40re((void *)&t34, t33);
                    }
                    {
                        void * t35 = gm_l0;
                        gm_tm4pc0emhrv1g t36;
                        gm_f_bump_q2i40re((void *)&t36, t35);
                    }
                    {
                        void * t37 = gm_l0;
                        gm_f_parse_cond_6sk4htm((void *)&gm_l11, (void *)NULL, cx, NULL, t37);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t38 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
                    if (t38) {
                    } else {
                        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    {
                        memmove(((uint8_t *)&gm_l5), (((uint8_t *)&gm_l11) + 8), 32);
                    }
                    void * t39 = gm_l0;
                    gm_t9qkh0rsooc8d t40 = gm_f_reject_assign_after_cond_utj4j69((void *)NULL, cx, NULL, t39);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l12 = t40;
                    uint8_t t41 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
                    if (t41) {
                    } else {
                        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    {
                        void * t42 = (void *)((uint8_t *)&F.l2);
                        void * t43 = gm_l0;
                        gm_t08olq97rscn3 t44 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l5));
                        gm_f_parse_block_tpg3f1i((void *)&gm_l13, (void *)NULL, cx, NULL, t43);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t45 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
                        if (t45) {
                        } else {
                            memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                            ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        gm_t79rbdv4rafe5 t46 = GM_LD(gm_t79rbdv4rafe5, (((uint8_t *)&gm_l13) + 8));
                        gm_tcuumjkg5eni6 t47;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t47 + 0), t44);
                        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t47 + 32), t46);
                        gm_b0_1 t48 = gm_f_push_0ie7e7i((void *)NULL, cx, NULL, t42, &t47);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                } else {
                    void * t49 = gm_l0;
                    gm_t9qkh0rsooc8d t50;
                    GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)66ULL));
                    uint8_t t51 = gm_f_nth_is_3fgqmcb(t49, ((uint64_t)1ULL), t50);
                    if (t51) {
                        {
                            void * t52 = gm_l0;
                            gm_tm4pc0emhrv1g t53;
                            gm_f_bump_q2i40re((void *)&t53, t52);
                        }
                        {
                            void * t54 = gm_l0;
                            gm_f_parse_block_tpg3f1i((void *)&gm_l14, (void *)NULL, cx, NULL, t54);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t55 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
                        if (t55) {
                        } else {
                            memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                            ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        {
                            gm_t79rbdv4rafe5 t56 = GM_LD(gm_t79rbdv4rafe5, (((uint8_t *)&gm_l14) + 8));
                            gm_ttja7ii61nila t57;
                            GM_ST(uint8_t, (uint8_t *)&t57 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t57 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t57 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t57 + 8), t56);
                            GM_ST(uint8_t, (uint8_t *)&F.l4 + 49, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l4 + 50, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l4 + 52, 0);
                            GM_ST(gm_ttja7ii61nila, ((uint8_t *)&F.l4), t57);
                            ((uint8_t *)&F.l4)[48] = 1;
                        }
                        goto gm_lb1;
                    } else {
                        {
                            {
                                void * t58 = gm_l0;
                                uint8_t t59 = gm_f_nth_is_name_oqhoobd(t58, ((uint64_t)1ULL));
                                if (!t59) {
                                    goto gm_lb5;
                                }
                                void * t60 = gm_l0;
                                gm_t9qkh0rsooc8d t61;
                                GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)60ULL));
                                uint8_t t62 = gm_f_nth_is_3fgqmcb(t60, ((uint64_t)2ULL), t61);
                                if (!t62) {
                                    goto gm_lb5;
                                }
                                {
                                    void * t63 = gm_l0;
                                    gm_tm4pc0emhrv1g t64;
                                    gm_f_bump_q2i40re((void *)&t64, t63);
                                }
                                {
                                    void * t65 = gm_l0;
                                    gm_b16_8 t66;
                                    GM_ST(void *, (uint8_t *)&t66, (void *)(gm_s1pvh8pfrs3ir));
                                    GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(6));
                                    gm_f_parse_name_figjvbe((void *)&gm_l15, (void *)NULL, cx, NULL, t65, t66);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t67 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                                if (t67) {
                                } else {
                                    memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                                    ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                    goto gm_fdone;
                                }
                                {
                                    memmove(((uint8_t *)&gm_l6), (((uint8_t *)&gm_l15) + 8), 32);
                                }
                                {
                                    void * t68 = gm_l0;
                                    gm_tm4pc0emhrv1g t69;
                                    gm_f_bump_q2i40re((void *)&t69, t68);
                                }
                                {
                                    void * t70 = gm_l0;
                                    gm_t08olq97rscn3 t71 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l6));
                                    gm_f_parse_capture_body_fgf89k2((void *)&gm_l16, (void *)NULL, cx, NULL, t70);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t72 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
                                    if (t72) {
                                    } else {
                                        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                                        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                        goto gm_fdone;
                                    }
                                    void * t73 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l16) + 8)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_ts686ckv8ehm2 t74;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t74 + 0), t71);
                                    GM_ST(void *, ((uint8_t *)&t74 + 32), t73);
                                    gm_ttja7ii61nila t75;
                                    GM_ST(uint8_t, (uint8_t *)&t75 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t75 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t75 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)1ULL));
                                    GM_ST(gm_ts686ckv8ehm2, ((uint8_t *)&t75 + 8), t74);
                                    GM_ST(uint8_t, (uint8_t *)&F.l4 + 49, 0);
                                    GM_ST(uint16_t, (uint8_t *)&F.l4 + 50, 0);
                                    GM_ST(uint32_t, (uint8_t *)&F.l4 + 52, 0);
                                    GM_ST(gm_ttja7ii61nila, ((uint8_t *)&F.l4), t75);
                                    ((uint8_t *)&F.l4)[48] = 1;
                                }
                                goto gm_lb1;
                            }
gm_lb5:;
                            goto gm_lb1;
                        }
gm_lb4:;
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t76 = gm_l0;
    uint32_t t77 = gm_l1;
    gm_tl874t2atnlh3 t78 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t76, t77));
    gm_l7 = t78;
    {
        void * t79 = gm_l0;
        gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_tl874t2atnlh3 t81 = gm_l7;
        gm_t9t5bnrf784qu t82 = GM_LD(gm_t9t5bnrf784qu, ((uint8_t *)&F.l4));
        gm_t99g4dkn8rrfb t83;
        GM_ST(uint32_t, (uint8_t *)&t83 + 84, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t83 + 0), t80);
        GM_ST(gm_t9t5bnrf784qu, ((uint8_t *)&t83 + 16), t82);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t83 + 72), t81);
        void * t84 = gm_f_new_ulodmu9((void *)NULL, cx, NULL, &t83, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k5evmv20cq6)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t85 = gm_l7;
        gm_tkb7965eurue0 t86;
        memset(&t86, 0, sizeof t86);
        GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)41ULL));
        GM_ST(void *, ((uint8_t *)&t86 + 8), t84);
        gm_tjvju1g01nmsh t87;
        gm_f_mk_expr_53qj7nd((void *)&t87, t79, &t86, GM_CONV(gm_cseahvg8v7p0vs, t85));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 0;
        GM_ST(gm_tjvju1g01nmsh, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), t87);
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
__attribute__((aligned(4))) void gm_f_parse_installs_opt_id008ej(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_installs_opt_id008ej F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* i */
    uint64_t gm_l2; /* depth */
    uint8_t gm_l3; /* found */
    gm_t3fcbuehh3bs2 gm_l4; /* k */
    GM_STACK_CHECK(&F, 1152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    gm_tghfakulimdv5 gm_l12;
    gm_t0u0j6voh3loe gm_l13;
    gm_l1 = ((uint64_t)0ULL);
    gm_l2 = ((uint64_t)0ULL);
    gm_l3 = ((uint8_t)0);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t11 = gm_l0;
                uint64_t t12 = gm_l1;
                gm_f_nth_c0r2nvs((void *)&gm_l4, t11, t12);
                uint64_t t13 = gm_l2;
                uint8_t t14 = (t13 > ((uint64_t)0ULL));
                if (t14) {
                    {
                        gm_t9qkh0rsooc8d t15;
                        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)62ULL));
                        uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                        uint8_t t17 = (uint8_t)(t16 == ((uint8_t)8ULL));
                        if (t17) {
                            gm_t9qkh0rsooc8d t18 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l4) + 8));
                            t17 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t18), ((uint8_t *)&t15));
                        }
                        uint8_t t19 = (uint8_t)(t17);
                        gm_t3fcbuehh3bs2 t20 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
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
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t21 + 8), t15);
                        if (t19) {
                            gm_l6 = ((uint8_t)1);
                        } else {
                            gm_t9qkh0rsooc8d t22;
                            GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)64ULL));
                            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)8ULL));
                            if (t24) {
                                gm_t9qkh0rsooc8d t25 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l4) + 8));
                                t24 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t25), ((uint8_t *)&t22));
                            }
                            uint8_t t26 = (uint8_t)(t24);
                            gm_t3fcbuehh3bs2 t27 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                            gm_t3fcbuehh3bs2 t28;
                            GM_ST(uint8_t, (uint8_t *)&t28 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t28 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t28 + 4, 0);
                            GM_ST(uint8_t, (uint8_t *)&t28 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t28 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t28 + 12, 0);
                            GM_ST(uint64_t, (uint8_t *)&t28 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t28 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)8ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t28 + 8), t22);
                            gm_l6 = t26;
                        }
                    }
                    uint8_t t29 = gm_l6;
                    if (t29) {
                        uint64_t t30 = gm_l2;
                        uint64_t r31; bool o32 = __builtin_add_overflow(t30, ((uint64_t)1ULL), &r31);
                        if (o32) gm_trap("integer overflow in `+`", gm_srcp33bek143l58, 410, 65);
                        uint64_t t33 = r31;
                        gm_l2 = t33;
                    }
                    {
                        gm_t9qkh0rsooc8d t34;
                        GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)63ULL));
                        uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                        uint8_t t36 = (uint8_t)(t35 == ((uint8_t)8ULL));
                        if (t36) {
                            gm_t9qkh0rsooc8d t37 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l4) + 8));
                            t36 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t37), ((uint8_t *)&t34));
                        }
                        uint8_t t38 = (uint8_t)(t36);
                        gm_t3fcbuehh3bs2 t39 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                        gm_t3fcbuehh3bs2 t40;
                        GM_ST(uint8_t, (uint8_t *)&t40 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t40 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t40 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&t40 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t40 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&t40 + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&t40 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&t40 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)8ULL));
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t40 + 8), t34);
                        if (t38) {
                            gm_l7 = ((uint8_t)1);
                        } else {
                            gm_t9qkh0rsooc8d t41;
                            GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)65ULL));
                            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)8ULL));
                            if (t43) {
                                gm_t9qkh0rsooc8d t44 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l4) + 8));
                                t43 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t44), ((uint8_t *)&t41));
                            }
                            uint8_t t45 = (uint8_t)(t43);
                            gm_t3fcbuehh3bs2 t46 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                            gm_t3fcbuehh3bs2 t47;
                            GM_ST(uint8_t, (uint8_t *)&t47 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t47 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t47 + 4, 0);
                            GM_ST(uint8_t, (uint8_t *)&t47 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t47 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t47 + 12, 0);
                            GM_ST(uint64_t, (uint8_t *)&t47 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t47 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)8ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t47 + 8), t41);
                            gm_l7 = t45;
                        }
                    }
                    uint8_t t48 = gm_l7;
                    if (t48) {
                        uint64_t t49 = gm_l2;
                        uint64_t r50; bool o51 = __builtin_sub_overflow(t49, ((uint64_t)1ULL), &r50);
                        if (o51) gm_trap("integer overflow in `-`", gm_srcp33bek143l58, 411, 65);
                        uint64_t t52 = r50;
                        gm_l2 = t52;
                    }
                    {
                        uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                        uint8_t t54 = (uint8_t)((t53 == ((uint8_t)10ULL)));
                        gm_t3fcbuehh3bs2 t55 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                        gm_t3fcbuehh3bs2 t56;
                        GM_ST(uint8_t, (uint8_t *)&t56 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t56 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t56 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t56 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t56 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&t56 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)10ULL));
                        if (t54) {
                            goto gm_lb1;
                        }
                    }
                } else {
                    gm_t9qkh0rsooc8d t57;
                    GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)56ULL));
                    uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                    uint8_t t59 = (uint8_t)(t58 == ((uint8_t)8ULL));
                    if (t59) {
                        gm_t9qkh0rsooc8d t60 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l4) + 8));
                        t59 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t60), ((uint8_t *)&t57));
                    }
                    uint8_t t61 = (uint8_t)(t59);
                    gm_t3fcbuehh3bs2 t62 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                    gm_t3fcbuehh3bs2 t63;
                    GM_ST(uint8_t, (uint8_t *)&t63 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t63 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t63 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t63 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t63 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t63 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t63 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t63 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t63 + 8), t57);
                    if (t61) {
                        uint64_t t64 = gm_l1;
                        uint8_t t65 = (t64 > ((uint64_t)0ULL));
                        gm_l3 = t65;
                        goto gm_lb1;
                    } else {
                        {
                            gm_t9qkh0rsooc8d t66;
                            GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)62ULL));
                            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)8ULL));
                            if (t68) {
                                gm_t9qkh0rsooc8d t69 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l4) + 8));
                                t68 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t69), ((uint8_t *)&t66));
                            }
                            uint8_t t70 = (uint8_t)(t68);
                            gm_t3fcbuehh3bs2 t71 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                            gm_t3fcbuehh3bs2 t72;
                            GM_ST(uint8_t, (uint8_t *)&t72 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t72 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t72 + 4, 0);
                            GM_ST(uint8_t, (uint8_t *)&t72 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t72 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t72 + 12, 0);
                            GM_ST(uint64_t, (uint8_t *)&t72 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t72 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)8ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t72 + 8), t66);
                            if (t70) {
                                gm_l8 = ((uint8_t)1);
                            } else {
                                gm_t9qkh0rsooc8d t73;
                                GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)64ULL));
                                uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                                uint8_t t75 = (uint8_t)(t74 == ((uint8_t)8ULL));
                                if (t75) {
                                    gm_t9qkh0rsooc8d t76 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l4) + 8));
                                    t75 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t76), ((uint8_t *)&t73));
                                }
                                uint8_t t77 = (uint8_t)(t75);
                                gm_t3fcbuehh3bs2 t78 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                                gm_t3fcbuehh3bs2 t79;
                                GM_ST(uint8_t, (uint8_t *)&t79 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t79 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t79 + 4, 0);
                                GM_ST(uint8_t, (uint8_t *)&t79 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t79 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t79 + 12, 0);
                                GM_ST(uint64_t, (uint8_t *)&t79 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&t79 + 24, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)8ULL));
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t79 + 8), t73);
                                gm_l8 = t77;
                            }
                        }
                        uint8_t t80 = gm_l8;
                        if (t80) {
                            gm_l2 = ((uint64_t)1ULL);
                        } else {
                            {
                                {
                                    uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                                    uint8_t t82 = (uint8_t)(t81 == ((uint8_t)0ULL));
                                    if (!t82) {
                                        goto gm_lb5;
                                    }
                                    gm_l11 = ((uint8_t)1);
                                    goto gm_lb4;
                                }
gm_lb5:;
                                {
                                    gm_l11 = ((uint8_t)0);
                                    goto gm_lb4;
                                }
gm_lb6:;
                                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 418, 24);
                            }
gm_lb4:;
                            uint8_t t83 = gm_l11;
                            if (t83) {
                                gm_l10 = ((uint8_t)1);
                            } else {
                                gm_t9qkh0rsooc8d t84;
                                GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)59ULL));
                                uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                                uint8_t t86 = (uint8_t)(t85 == ((uint8_t)8ULL));
                                if (t86) {
                                    gm_t9qkh0rsooc8d t87 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l4) + 8));
                                    t86 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t87), ((uint8_t *)&t84));
                                }
                                uint8_t t88 = (uint8_t)(t86);
                                gm_t3fcbuehh3bs2 t89 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                                gm_t3fcbuehh3bs2 t90;
                                GM_ST(uint8_t, (uint8_t *)&t90 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t90 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t90 + 4, 0);
                                GM_ST(uint8_t, (uint8_t *)&t90 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t90 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t90 + 12, 0);
                                GM_ST(uint64_t, (uint8_t *)&t90 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&t90 + 24, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)8ULL));
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t90 + 8), t84);
                                gm_l10 = t88;
                            }
                            uint8_t t91 = gm_l10;
                            if (t91) {
                                gm_l9 = ((uint8_t)1);
                            } else {
                                gm_t9qkh0rsooc8d t92;
                                GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)0ULL));
                                uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                                uint8_t t94 = (uint8_t)(t93 == ((uint8_t)8ULL));
                                if (t94) {
                                    gm_t9qkh0rsooc8d t95 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l4) + 8));
                                    t94 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t95), ((uint8_t *)&t92));
                                }
                                uint8_t t96 = (uint8_t)(t94);
                                gm_t3fcbuehh3bs2 t97 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                                gm_t3fcbuehh3bs2 t98;
                                GM_ST(uint8_t, (uint8_t *)&t98 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t98 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t98 + 4, 0);
                                GM_ST(uint8_t, (uint8_t *)&t98 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t98 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t98 + 12, 0);
                                GM_ST(uint64_t, (uint8_t *)&t98 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&t98 + 24, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)8ULL));
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t98 + 8), t92);
                                gm_l9 = t96;
                            }
                            uint8_t t99 = gm_l9;
                            uint8_t t100 = (uint8_t)!t99;
                            if (t100) {
                                goto gm_lb1;
                            }
                        }
                    }
                }
                uint64_t t101 = gm_l1;
                uint64_t r102; bool o103 = __builtin_add_overflow(t101, ((uint64_t)1ULL), &r102);
                if (o103) gm_trap("integer overflow in `+`", gm_srcp33bek143l58, 421, 9);
                uint64_t t104 = r102;
                gm_l1 = t104;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint8_t t105 = gm_l3;
    uint8_t t106 = (uint8_t)!t105;
    if (t106) {
        gm_th2lqbo77pvsc t107;
        memset(&t107, 0, sizeof t107);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 0;
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), t107);
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t108;
        gm_f_list_vp1djv1((void *)&t108, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t108;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb7;
            }
            {
                {
                    void * t109 = (void *)((uint8_t *)&F.l5);
                    void * t110 = gm_l0;
                    gm_toh0ootodhjue t111;
                    GM_ST(uint8_t, ((uint8_t *)&t111 + 0), ((uint8_t)1));
                    GM_ST(uint8_t, ((uint8_t *)&t111 + 1), ((uint8_t)0));
                    GM_ST(uint8_t, ((uint8_t *)&t111 + 2), ((uint8_t)0));
                    gm_f_parse_type_in_bvi7uav((void *)&gm_l12, (void *)NULL, cx, NULL, t110, t111);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t112 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
                    if (t112) {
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
                    gm_b0_1 t113 = gm_f_push_d943vgp((void *)NULL, cx, NULL, t109, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l12) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t114 = gm_l0;
                gm_t9qkh0rsooc8d t115;
                GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)0ULL));
                uint8_t t116 = gm_f_eat_qmock9g(t114, t115);
                uint8_t t117 = (uint8_t)!t116;
                if (t117) {
                    goto gm_lb7;
                }
            }
gm_lb9:;
        }
    }
gm_lb7:;
    void * t118 = gm_l0;
    gm_b16_8 t119;
    GM_ST(void *, (uint8_t *)&t119, (void *)(gm_ssp6molhm7a6p));
    GM_ST(uintptr_t, (uint8_t *)&t119 + 8, (uintptr_t)(37));
    gm_t9qkh0rsooc8d t120;
    GM_ST(uint8_t, ((uint8_t *)&t120 + 0), ((uint8_t)56ULL));
    gm_t0u0j6voh3loe t121 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t118, t120, t119);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t121;
    uint8_t t122 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
    if (t122) {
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
    gm_tl874t2atnlh3 t123 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l13) + 4));
    {
        gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_th2lqbo77pvsc t125;
        GM_ST(uint8_t, (uint8_t *)&t125 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t125 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t125 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t125), t124);
        ((uint8_t *)&t125)[16] = 1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 0;
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), t125);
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
inline __attribute__((aligned(4))) void gm_f_parse_labeled_block_s1cpmi0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_parse_labeled_block_s1cpmi0 F;
    void * gm_l0; /* p */
    gm_t08olq97rscn3 gm_l2; /* l */
    GM_STACK_CHECK(&F, 169u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        uint8_t t4 = (uint8_t)((((uint8_t *)a1))[32] != 0);
        if (t4) {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)a1), 32);
        } else {
            void * t5 = gm_l0;
            gm_f_parse_block_tpg3f1i((void *)&(*(gm_toc4mrkn2e7o9 *)gm_out), (void *)NULL, cx, NULL, t5);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
        }
        void * t6 = gm_l0;
        void * t7 = (void *)(((uint8_t *)t6) + 88);
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
        gm_b0_1 t9 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t7, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t10 = gm_l0;
        gm_f_parse_block_tpg3f1i((void *)&F.ret, (void *)NULL, cx, NULL, t10);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
        goto gm_ld3_1;
    }
    {
        void * t11 = gm_l0;
        void * t12 = (void *)(((uint8_t *)t11) + 88);
        gm_th2lqbo77pvsc t13;
        gm_f_pop_vr08sii((void *)&t13, t12);
    }
    goto gm_ls14;
gm_ld3_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t15 = gm_l0;
        void * t16 = (void *)(((uint8_t *)t15) + 88);
        gm_th2lqbo77pvsc t17;
        gm_f_pop_vr08sii((void *)&t17, t16);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls14:;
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
inline __attribute__((aligned(4))) void gm_f_parse_let_else_e2n01r7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_let_else_e2n01r7 F;
    gm_t08olq97rscn3 gm_l4; /* c */
    GM_STACK_CHECK(&F, 1604u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_tu9pbadek2rhj gm_l5;
    gm_tghfakulimdv5 gm_l6;
    void * t6 = F.l0;
    uint8_t t7 = gm_f_binds_ahead_e3p74o2(t6);
    uint8_t t8 = (uint8_t)!t7;
    if (t8) {
        gm_tn7kidprbh6i3 t9;
        memset(&t9, 0, sizeof t9);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out))[0] = 0;
        GM_ST(gm_tn7kidprbh6i3, ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 8), t9);
        goto gm_fdone;
    }
    {
        void * t10 = F.l0;
        gm_closure t11 = ((gm_closure){(void *)gm_f_fn_3cgmi89, (void *)&F.h, cx});
        gm_f_speculate_j6q99ri((void *)&gm_l5, (void *)NULL, cx, NULL, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l5))[64] != 0);
    if (t12) {
        memmove(((uint8_t *)&F.l1), ((uint8_t *)&gm_l5), 64);
    } else {
        gm_tn7kidprbh6i3 t13;
        memset(&t13, 0, sizeof t13);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out))[0] = 0;
        GM_ST(gm_tn7kidprbh6i3, ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 8), t13);
        goto gm_fdone;
    }
    {
        void * t14 = F.l0;
        gm_tm4pc0emhrv1g t15;
        gm_f_bump_q2i40re((void *)&t15, t14);
    }
    {
        void * t16 = F.l0;
        gm_f_parse_expr_bkb2n6e((void *)&gm_l6, (void *)NULL, cx, NULL, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t17) {
    } else {
        memset(&(*(gm_tikd80p3n6gev *)gm_out), 0, sizeof (*(gm_tikd80p3n6gev *)gm_out));
        ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l6) + 8), 96);
    }
    {
        {
            uint8_t t18 = GM_LD(uint8_t, ((((uint8_t *)&F.l2) + 8) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)14ULL));
            if (!t19) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l3), ((((uint8_t *)&F.l2) + 8) + 8), 64);
            }
            {
                {
                    uint8_t t20 = (uint8_t)(((((uint8_t *)&F.l3) + 8))[32] != 0);
                    if (!t20) {
                        goto gm_lb4;
                    }
                    {
                        memmove(((uint8_t *)&gm_l4), (((uint8_t *)&F.l3) + 8), 32);
                    }
                    void * t21 = F.l0;
                    gm_tl874t2atnlh3 t22 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l4) + 16));
                    gm_b16_8 t23;
                    GM_ST(void *, (uint8_t *)&t23, (void *)(gm_sitbu884cbr46));
                    GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(95));
                    gm_b0_1 t24 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t21, t22, t23);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t25 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l2)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tlkcd2an9gatb t26;
                        memset(&t26, 0, sizeof t26);
                        GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)2ULL));
                        GM_ST(void *, ((uint8_t *)&t26 + 8), t25);
                        gm_tn7kidprbh6i3 t27;
                        GM_ST(uint8_t, (uint8_t *)&t27 + 121, 0);
                        GM_ST(uint16_t, (uint8_t *)&t27 + 122, 0);
                        GM_ST(uint32_t, (uint8_t *)&t27 + 124, 0);
                        GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&t27), t26);
                        ((uint8_t *)&t27)[120] = 1;
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out))[0] = 0;
                        GM_ST(gm_tn7kidprbh6i3, ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 8), t27);
                        goto gm_fdone;
                    }
                }
gm_lb4:;
            }
gm_lb3:;
            {
                void * t28 = GM_LD(void *, ((uint8_t *)&F.l3));
                void * t29 = GM_LD(void *, (((uint8_t *)&F.l3) + 48));
                gm_t473rhe80jeqp t30 = GM_LD(gm_t473rhe80jeqp, ((uint8_t *)&F.l1));
                gm_tl63sg7qvj9at t31;
                GM_ST(gm_t473rhe80jeqp, ((uint8_t *)&t31 + 0), t30);
                GM_ST(void *, ((uint8_t *)&t31 + 64), t28);
                GM_ST(void *, ((uint8_t *)&t31 + 72), t29);
                gm_tlkcd2an9gatb t32;
                memset(&t32, 0, sizeof t32);
                GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)6ULL));
                GM_ST(gm_tl63sg7qvj9at, ((uint8_t *)&t32 + 8), t31);
                gm_tn7kidprbh6i3 t33;
                GM_ST(uint8_t, (uint8_t *)&t33 + 121, 0);
                GM_ST(uint16_t, (uint8_t *)&t33 + 122, 0);
                GM_ST(uint32_t, (uint8_t *)&t33 + 124, 0);
                GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&t33), t32);
                ((uint8_t *)&t33)[120] = 1;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out))[0] = 0;
                GM_ST(gm_tn7kidprbh6i3, ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 8), t33);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        uint8_t t34 = gm_f_is_flat_tuple_bv2583m(&(*(gm_t473rhe80jeqp *)((uint8_t *)&F.l1)));
        if (t34) {
            void * t35 = F.l0;
            gm_tl874t2atnlh3 t36 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 48));
            gm_b16_8 t37;
            GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s7uksg2gnjrvn));
            GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(121));
            gm_b0_1 t38 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t35, t36, t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t39 = F.l0;
            gm_tl874t2atnlh3 t40 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 48));
            gm_b16_8 t41;
            GM_ST(void *, (uint8_t *)&t41, (void *)(gm_s9akpbuv78p3m));
            GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(108));
            gm_b0_1 t42 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t39, t40, t41);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    {
        void * t43 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tlkcd2an9gatb t44;
        memset(&t44, 0, sizeof t44);
        GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)2ULL));
        GM_ST(void *, ((uint8_t *)&t44 + 8), t43);
        gm_tn7kidprbh6i3 t45;
        GM_ST(uint8_t, (uint8_t *)&t45 + 121, 0);
        GM_ST(uint16_t, (uint8_t *)&t45 + 122, 0);
        GM_ST(uint32_t, (uint8_t *)&t45 + 124, 0);
        GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&t45), t44);
        ((uint8_t *)&t45)[120] = 1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out))[0] = 0;
        GM_ST(gm_tn7kidprbh6i3, ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 8), t45);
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
inline __attribute__((aligned(4))) void gm_f_parse_match_1lcgsrh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_match_1lcgsrh F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    void * gm_l2; /* scrutinee */
    gm_b16_8 gm_l3; /* arms */
    gm_tl874t2atnlh3 gm_l4; /* whole */
    GM_STACK_CHECK(&F, 646u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tghfakulimdv5 gm_l5;
    gm_t0u0j6voh3loe gm_l6;
    gm_t9qkh0rsooc8d gm_l7;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l1 = t3;
    {
        void * t4 = gm_l0;
        gm_tm4pc0emhrv1g t5;
        gm_f_bump_q2i40re((void *)&t5, t4);
    }
    {
        void * t6 = gm_l0;
        gm_f_parse_head_expr_6sofdhn((void *)&gm_l5, (void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t7) {
    } else {
        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t8 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l5) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t8;
    }
    void * t9 = gm_l0;
    gm_b16_8 t10;
    GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sd48v0fh5kl37));
    GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(23));
    gm_t9qkh0rsooc8d t11;
    GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)66ULL));
    gm_t0u0j6voh3loe t12 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t9, t11, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t12;
    uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t13) {
    } else {
        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t14 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l6) + 4));
    void * t15 = gm_l0;
    gm_t9qkh0rsooc8d t16 = gm_f_enter_5bf793b((void *)NULL, cx, NULL, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t16;
    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t17) {
    } else {
        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t18 = gm_l0;
    gm_b16_8 t19 = gm_f_parse_arms_24fl9da((void *)NULL, cx, NULL, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t19;
    void * t20 = gm_l0;
    gm_f_leave_rb20u32(t20);
    void * t21 = gm_l0;
    uint32_t t22 = gm_l1;
    gm_tl874t2atnlh3 t23 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t21, t22));
    gm_l4 = t23;
    {
        void * t24 = gm_l0;
        void * t25 = gm_l2;
        gm_b16_8 t26 = gm_l3;
        gm_tl874t2atnlh3 t27 = gm_l4;
        gm_tiacef8jroje2 t28;
        GM_ST(uint32_t, (uint8_t *)&t28 + 36, 0);
        GM_ST(void *, ((uint8_t *)&t28 + 0), t25);
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 8), t26);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t28 + 24), t27);
        void * t29 = gm_f_new_lrokjci((void *)NULL, cx, NULL, &t28, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k8hc4433gid)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t30 = gm_l4;
        gm_tkb7965eurue0 t31;
        memset(&t31, 0, sizeof t31);
        GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)42ULL));
        GM_ST(void *, ((uint8_t *)&t31 + 8), t29);
        gm_tjvju1g01nmsh t32;
        gm_f_mk_expr_53qj7nd((void *)&t32, t24, &t31, GM_CONV(gm_cseahvg8v7p0vs, t30));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 0;
        GM_ST(gm_tjvju1g01nmsh, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), t32);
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
__attribute__((aligned(4))) void gm_f_parse_name_stmt_nb6mtgu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_name_stmt_nb6mtgu F;
    void * gm_l0; /* p */
    gm_t08olq97rscn3 gm_l1; /* label */
    GM_STACK_CHECK(&F, 1950u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l3;
    gm_t3fcbuehh3bs2 gm_l4;
    gm_t4jn8fl3lmk5k gm_l5;
    gm_tghfakulimdv5 gm_l6;
    gm_tghfakulimdv5 gm_l7;
    gm_ta8qa3lgiolvh gm_l8;
    gm_tikd80p3n6gev gm_l9;
    gm_tn7kidprbh6i3 gm_l10;
    {
        {
            {
                void * t9 = gm_l0;
                gm_f_kind_k239kpg((void *)&gm_l4, t9);
            }
            {
                {
                    uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                    uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
                    if (!t11) {
                        goto gm_lb4;
                    }
                    gm_l3 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l3 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 99, 8);
            }
gm_lb3:;
            uint8_t t12 = gm_l3;
            if (!t12) {
                goto gm_lb2;
            }
            void * t13 = gm_l0;
            gm_t9qkh0rsooc8d t14;
            GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)56ULL));
            uint8_t t15 = gm_f_nth_is_3fgqmcb(t13, ((uint64_t)1ULL), t14);
            if (!t15) {
                goto gm_lb2;
            }
            {
                void * t16 = gm_l0;
                gm_t3fcbuehh3bs2 t17;
                gm_f_nth_c0r2nvs((void *)&t17, t16, ((uint64_t)2ULL));
                gm_t9qkh0rsooc8d t18;
                GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)12ULL));
                gm_t9qkh0rsooc8d t19;
                GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)30ULL));
                gm_t9qkh0rsooc8d t20;
                GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)31ULL));
                gm_t3fcbuehh3bs2 t21;
                GM_ST(uint8_t, (uint8_t *)&t21 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t21 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t21 + 4, 0);
                GM_ST(uint8_t, (uint8_t *)&t21 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t21 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t21 + 12, 0);
                GM_ST(uint64_t, (uint8_t *)&t21 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t21 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)2ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t21 + 8), t18);
                gm_t3fcbuehh3bs2 t22;
                GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
                GM_ST(uint8_t, (uint8_t *)&t22 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t22 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t22 + 12, 0);
                GM_ST(uint64_t, (uint8_t *)&t22 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t22 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)2ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t22 + 8), t19);
                gm_t3fcbuehh3bs2 t23;
                GM_ST(uint8_t, (uint8_t *)&t23 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t23 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t23 + 4, 0);
                GM_ST(uint8_t, (uint8_t *)&t23 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t23 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t23 + 12, 0);
                GM_ST(uint64_t, (uint8_t *)&t23 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t23 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)2ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t23 + 8), t20);
                gm_t41cj6gvba3r8 t24;
                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t24 + 0), t21);
                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t24 + 32), t22);
                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t24 + 64), t23);
                uint8_t t25 = 0;
                if (gm_eqt7ftn1841u(((uint8_t *)&t24) + 0, ((uint8_t *)&t17))) t25 = 1;
                if (gm_eqt7ftn1841u(((uint8_t *)&t24) + 32, ((uint8_t *)&t17))) t25 = 1;
                if (gm_eqt7ftn1841u(((uint8_t *)&t24) + 64, ((uint8_t *)&t17))) t25 = 1;
                uint8_t t26 = (uint8_t)(t25);
                if (!t26) {
                    goto gm_lb2;
                }
            }
            {
                void * t27 = gm_l0;
                gm_b16_8 t28;
                GM_ST(void *, (uint8_t *)&t28, (void *)(gm_so7em1q8clnib));
                GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(7));
                gm_f_parse_ident_n2c6b75((void *)&gm_l5, (void *)NULL, cx, NULL, t27, t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t29 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
            if (t29) {
            } else {
                memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                memmove(((uint8_t *)&gm_l1), (((uint8_t *)&gm_l5) + 8), 32);
            }
            {
                void * t30 = gm_l0;
                gm_tm4pc0emhrv1g t31;
                gm_f_bump_q2i40re((void *)&t31, t30);
            }
            void * t32 = gm_l0;
            gm_t9qkh0rsooc8d t33;
            GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)30ULL));
            uint8_t t34 = gm_f_at_kw_p0r3sr9(t32, t33);
            if (t34) {
                void * t35 = gm_l0;
                gm_t08olq97rscn3 t36 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l1));
                gm_t1s75i08qtptd t37;
                GM_ST(uint8_t, (uint8_t *)&t37 + 33, 0);
                GM_ST(uint16_t, (uint8_t *)&t37 + 34, 0);
                GM_ST(uint32_t, (uint8_t *)&t37 + 36, 0);
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t37), t36);
                ((uint8_t *)&t37)[32] = 1;
                gm_f_parse_while_gvp1mcm((void *)&(*(gm_togpcjmf3fvtg *)gm_out), (void *)NULL, cx, NULL, t35, &t37);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
            void * t38 = gm_l0;
            gm_t9qkh0rsooc8d t39;
            GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)12ULL));
            uint8_t t40 = gm_f_at_kw_p0r3sr9(t38, t39);
            if (t40) {
                {
                    void * t41 = gm_l0;
                    gm_t08olq97rscn3 t42 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l1));
                    gm_t1s75i08qtptd t43;
                    GM_ST(uint8_t, (uint8_t *)&t43 + 33, 0);
                    GM_ST(uint16_t, (uint8_t *)&t43 + 34, 0);
                    GM_ST(uint32_t, (uint8_t *)&t43 + 36, 0);
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t43), t42);
                    ((uint8_t *)&t43)[32] = 1;
                    gm_f_parse_for_q8vk3da((void *)&gm_l6, (void *)NULL, cx, NULL, t41, &t43);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t44 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
                if (t44) {
                } else {
                    memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                    ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    void * t45 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l6) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tlkcd2an9gatb t46;
                    memset(&t46, 0, sizeof t46);
                    GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)2ULL));
                    GM_ST(void *, ((uint8_t *)&t46 + 8), t45);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
                    GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t46);
                    goto gm_fdone;
                }
            }
            {
                void * t47 = gm_l0;
                gm_t08olq97rscn3 t48 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l1));
                gm_t1s75i08qtptd t49;
                GM_ST(uint8_t, (uint8_t *)&t49 + 33, 0);
                GM_ST(uint16_t, (uint8_t *)&t49 + 34, 0);
                GM_ST(uint32_t, (uint8_t *)&t49 + 36, 0);
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t49), t48);
                ((uint8_t *)&t49)[32] = 1;
                gm_f_parse_with_hlmj8pt((void *)&gm_l7, (void *)NULL, cx, NULL, t47, &t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t50 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
            if (t50) {
            } else {
                memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                void * t51 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l7) + 8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tlkcd2an9gatb t52;
                memset(&t52, 0, sizeof t52);
                GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)2ULL));
                GM_ST(void *, ((uint8_t *)&t52 + 8), t51);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
                GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t52);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t53 = gm_l0;
    uint8_t t54 = gm_f_binding_ahead_cjedtav(t53);
    if (t54) {
        gm_b16_8 t55 = gm_f_empty_slice_atlcs4j();
        void * t56 = gm_l0;
        gm_f_parse_binding_ojaae7v((void *)&gm_l8, (void *)NULL, cx, NULL, t56);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t57 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
        if (t57) {
        } else {
            memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
            ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_tv2uf4leil5hq t58 = GM_LD(gm_tv2uf4leil5hq, (((uint8_t *)&gm_l8) + 8));
        gm_taiafe1jasg4m t59;
        GM_ST(gm_b16_8, ((uint8_t *)&t59 + 0), t55);
        GM_ST(gm_tv2uf4leil5hq, ((uint8_t *)&t59 + 16), t58);
        gm_tlkcd2an9gatb t60;
        memset(&t60, 0, sizeof t60);
        GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)0ULL));
        GM_ST(gm_taiafe1jasg4m, ((uint8_t *)&t60 + 8), t59);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
        GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t60);
        goto gm_fdone;
    }
    {
        {
            {
                void * t61 = gm_l0;
                gm_f_parse_let_else_e2n01r7((void *)&gm_l9, (void *)NULL, cx, NULL, t61);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t62 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
            if (t62) {
            } else {
                memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                memmove(((uint8_t *)&gm_l10), (((uint8_t *)&gm_l9) + 8), 128);
            }
            uint8_t t63 = (uint8_t)((((uint8_t *)&gm_l10))[120] != 0);
            if (!t63) {
                goto gm_lb7;
            }
            {
                memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l10), 120);
            }
            {
                gm_tlkcd2an9gatb t64 = GM_LD(gm_tlkcd2an9gatb, ((uint8_t *)&F.l2));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
                GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t64);
                goto gm_fdone;
            }
        }
gm_lb7:;
    }
gm_lb6:;
    void * t65 = gm_l0;
    gm_f_parse_expr_or_assign_btc70ah((void *)&(*(gm_togpcjmf3fvtg *)gm_out), (void *)NULL, cx, NULL, t65);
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
inline __attribute__((aligned(4))) void gm_f_parse_rhs_9susfpi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_parse_rhs_9susfpi F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* targets */
    gm_tl874t2atnlh3 gm_l4; /* last */
    GM_STACK_CHECK(&F, 1270u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tghfakulimdv5 gm_l5;
    uint8_t gm_l6;
    gm_tghfakulimdv5 gm_l7;
    {
        void * t5 = gm_l0;
        gm_f_parse_expr_bkb2n6e((void *)&gm_l5, (void *)NULL, cx, NULL, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t6 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t6) {
    } else {
        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l5) + 8), 96);
    }
    uint64_t t7 = gm_l1;
    uint8_t t8 = (t7 < ((uint64_t)2ULL));
    if (t8) {
        gm_l6 = ((uint8_t)1);
    } else {
        void * t9 = gm_l0;
        gm_t9qkh0rsooc8d t10;
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)57ULL));
        uint8_t t11 = gm_f_at_54906rm(t9, t10);
        uint8_t t12 = (uint8_t)!t11;
        gm_l6 = t12;
    }
    uint8_t t13 = gm_l6;
    if (t13) {
        gm_tjvju1g01nmsh t14 = GM_LD(gm_tjvju1g01nmsh, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 0;
        GM_ST(gm_tjvju1g01nmsh, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), t14);
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t15;
        gm_f_list_fvvkq82((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t15;
    }
    {
        void * t16 = (void *)((uint8_t *)&F.l3);
        gm_t1s75i08qtptd t17;
        memset(&t17, 0, sizeof t17);
        gm_tjvju1g01nmsh t18 = GM_LD(gm_tjvju1g01nmsh, ((uint8_t *)&F.l2));
        gm_t210hqmf9borq t19;
        GM_ST(uint8_t, (uint8_t *)&t19 + 137, 0);
        GM_ST(uint16_t, (uint8_t *)&t19 + 138, 0);
        GM_ST(uint32_t, (uint8_t *)&t19 + 140, 0);
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t19 + 0), t17);
        GM_ST(gm_tjvju1g01nmsh, ((uint8_t *)&t19 + 40), t18);
        GM_ST(uint8_t, ((uint8_t *)&t19 + 136), ((uint8_t)0));
        gm_b0_1 t20 = gm_f_push_l8mrumu((void *)NULL, cx, NULL, t16, &t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t21 = gm_l0;
            gm_t9qkh0rsooc8d t22;
            GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)57ULL));
            uint8_t t23 = gm_f_eat_qmock9g(t21, t22);
            if (!t23) {
                goto gm_lb1;
            }
            {
                void * t24 = (void *)((uint8_t *)&F.l3);
                gm_t1s75i08qtptd t25;
                memset(&t25, 0, sizeof t25);
                void * t26 = gm_l0;
                gm_f_parse_expr_bkb2n6e((void *)&gm_l7, (void *)NULL, cx, NULL, t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t27 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                if (t27) {
                } else {
                    memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                    ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                gm_tjvju1g01nmsh t28 = GM_LD(gm_tjvju1g01nmsh, (((uint8_t *)&gm_l7) + 8));
                gm_t210hqmf9borq t29;
                GM_ST(uint8_t, (uint8_t *)&t29 + 137, 0);
                GM_ST(uint16_t, (uint8_t *)&t29 + 138, 0);
                GM_ST(uint32_t, (uint8_t *)&t29 + 140, 0);
                GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t29 + 0), t25);
                GM_ST(gm_tjvju1g01nmsh, ((uint8_t *)&t29 + 40), t28);
                GM_ST(uint8_t, ((uint8_t *)&t29 + 136), ((uint8_t)0));
                gm_b0_1 t30 = gm_f_push_l8mrumu((void *)NULL, cx, NULL, t24, &t29);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t31 = GM_LD(void *, ((uint8_t *)&F.l3));
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
    uint64_t r34; bool o35 = __builtin_sub_overflow(t33, ((uint64_t)1ULL), &r34);
    if (o35) gm_trap("integer overflow in `-`", gm_srcp33bek143l58, 211, 19);
    uint64_t t36 = r34;
    if ((uintptr_t)t36 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t36, t32, gm_srcp33bek143l58, 211, 13);
    gm_tl874t2atnlh3 t37 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t31) + (uintptr_t)t36 * 144) + 40) + 80));
    gm_l4 = t37;
    {
        void * t38 = gm_l0;
        gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_tl874t2atnlh3 t40 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l2) + 80));
        gm_tl874t2atnlh3 t41 = gm_l4;
        gm_tkb7965eurue0 t42;
        memset(&t42, 0, sizeof t42);
        GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)10ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t42 + 8), t39);
        gm_tl874t2atnlh3 t43 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t40), GM_CONV(gm_cseahvg8v7p0vs, t41)));
        gm_tjvju1g01nmsh t44;
        gm_f_mk_expr_53qj7nd((void *)&t44, t38, &t42, GM_CONV(gm_cseahvg8v7p0vs, t43));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 0;
        GM_ST(gm_tjvju1g01nmsh, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), t44);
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
inline __attribute__((aligned(4))) void gm_f_parse_stmt_40aalpm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_stmt_40aalpm F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    GM_STACK_CHECK(&F, 461u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_togpcjmf3fvtg gm_l3;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l1 = t3;
    {
        void * t4 = gm_l0;
        gm_f_parse_stmt_kind_tji0utd((void *)&gm_l3, (void *)NULL, cx, NULL, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t5) {
    } else {
        memset(&(*(gm_tp2ggrdijaa14 *)gm_out), 0, sizeof (*(gm_tp2ggrdijaa14 *)gm_out));
        ((uint8_t *)&(*(gm_tp2ggrdijaa14 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tp2ggrdijaa14 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l3) + 8), 120);
    }
    {
        void * t6 = gm_l0;
        uint32_t t7 = gm_f_next_id_a7upaf4(t6);
        void * t8 = gm_l0;
        uint32_t t9 = gm_l1;
        gm_tlkcd2an9gatb t10 = GM_LD(gm_tlkcd2an9gatb, ((uint8_t *)&F.l2));
        gm_tl874t2atnlh3 t11 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t8, t9));
        gm_te4hbpnf5nka0 t12;
        GM_ST(uint32_t, (uint8_t *)&t12 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t12 + 140, 0);
        GM_ST(uint32_t, ((uint8_t *)&t12 + 0), t7);
        GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&t12 + 8), t10);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t12 + 128), t11);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tp2ggrdijaa14 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tp2ggrdijaa14 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tp2ggrdijaa14 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tp2ggrdijaa14 *)gm_out))[0] = 0;
        GM_ST(gm_te4hbpnf5nka0, ((uint8_t *)&(*(gm_tp2ggrdijaa14 *)gm_out) + 8), t12);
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
__attribute__((aligned(4))) void gm_f_parse_stmt_kind_tji0utd(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_stmt_kind_tji0utd F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* attrs */
    uint8_t gm_l2; /* is_err */
    GM_STACK_CHECK(&F, 2375u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_togpcjmf3fvtg gm_l5;
    gm_t3fcbuehh3bs2 gm_l6;
    gm_tt7ek1a8bopcl gm_l7;
    gm_ta8qa3lgiolvh gm_l8;
    gm_tp2ggrdijaa14 gm_l9;
    gm_t5q7g12jsm3oo gm_l10;
    gm_toc4mrkn2e7o9 gm_l11;
    gm_ta8qa3lgiolvh gm_l12;
    gm_tikd80p3n6gev gm_l13;
    gm_tn7kidprbh6i3 gm_l14;
    {
        void * t27 = gm_l0;
        gm_f_kind_k239kpg((void *)&gm_l6, t27);
    }
    {
        {
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)7ULL));
            if (!t29) {
                goto gm_lb2;
            }
            {
                void * t30 = gm_l0;
                gm_f_parse_attrs_imvfdlq((void *)&gm_l7, (void *)NULL, cx, NULL, t30);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t31 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
            if (t31) {
            } else {
                memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
            gm_l1 = t32;
            void * t33 = gm_l0;
            uint8_t t34 = gm_f_binding_ahead_cjedtav(t33);
            uint8_t t35 = (uint8_t)!t34;
            if (t35) {
                void * t36 = gm_l0;
                gm_b16_8 t37;
                GM_ST(void *, (uint8_t *)&t37, (void *)(gm_sl8fmedd9kk64));
                GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(33));
                gm_b0_1 t38 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t36, t37);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                gm_b16_8 t39 = gm_l1;
                void * t40 = gm_l0;
                gm_f_parse_binding_ojaae7v((void *)&gm_l8, (void *)NULL, cx, NULL, t40);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t41 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
                if (t41) {
                } else {
                    memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                    ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                gm_tv2uf4leil5hq t42 = GM_LD(gm_tv2uf4leil5hq, (((uint8_t *)&gm_l8) + 8));
                gm_taiafe1jasg4m t43;
                GM_ST(gm_b16_8, ((uint8_t *)&t43 + 0), t39);
                GM_ST(gm_tv2uf4leil5hq, ((uint8_t *)&t43 + 16), t42);
                gm_tlkcd2an9gatb t44;
                memset(&t44, 0, sizeof t44);
                GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)0ULL));
                GM_ST(gm_taiafe1jasg4m, ((uint8_t *)&t44 + 8), t43);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
                GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t44);
                goto gm_fdone;
            }
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t46 = (uint8_t)(t45 == ((uint8_t)2ULL));
                    if (!t46) {
                        goto gm_lb5;
                    }
                    uint8_t t47 = GM_LD(uint8_t, ((((uint8_t *)&gm_l6) + 8) + 0));
                    uint8_t t48 = (uint8_t)(t47 == ((uint8_t)4ULL));
                    if (!t48) {
                        goto gm_lb5;
                    }
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t50 = (uint8_t)(t49 == ((uint8_t)2ULL));
                    if (!t50) {
                        goto gm_lb6;
                    }
                    uint8_t t51 = GM_LD(uint8_t, ((((uint8_t *)&gm_l6) + 8) + 0));
                    uint8_t t52 = (uint8_t)(t51 == ((uint8_t)8ULL));
                    if (!t52) {
                        goto gm_lb6;
                    }
                    goto gm_lb4;
                }
gm_lb6:;
                goto gm_lb3;
            }
gm_lb4:;
            void * t53 = gm_l0;
            gm_t9qkh0rsooc8d t54;
            GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)8ULL));
            uint8_t t55 = gm_f_at_kw_p0r3sr9(t53, t54);
            gm_l2 = t55;
            {
                void * t56 = gm_l0;
                gm_tm4pc0emhrv1g t57;
                gm_f_bump_q2i40re((void *)&t57, t56);
            }
            {
                void * t58 = gm_l0;
                gm_f_parse_defer_body_log60it((void *)&gm_l9, (void *)NULL, cx, NULL, t58);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t59 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
            if (t59) {
            } else {
                memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l9) + 8), 144);
            }
            {
                uint8_t t60 = gm_l2;
                void * t61 = gm_f_new_0oj2e9g((void *)NULL, cx, NULL, &(*(gm_te4hbpnf5nka0 *)((uint8_t *)&F.l3)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k0k31ic9i5v)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tgtub0v94d5u5 t62;
                GM_ST(uint8_t, (uint8_t *)&t62 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t62 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t62 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t62 + 0), t60);
                GM_ST(void *, ((uint8_t *)&t62 + 8), t61);
                gm_tlkcd2an9gatb t63;
                memset(&t63, 0, sizeof t63);
                GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)3ULL));
                GM_ST(gm_tgtub0v94d5u5, ((uint8_t *)&t63 + 8), t62);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
                GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t63);
                goto gm_fdone;
            }
        }
gm_lb3:;
        {
            uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t65 = (uint8_t)(t64 == ((uint8_t)2ULL));
            if (!t65) {
                goto gm_lb7;
            }
            uint8_t t66 = GM_LD(uint8_t, ((((uint8_t *)&gm_l6) + 8) + 0));
            uint8_t t67 = (uint8_t)(t66 == ((uint8_t)29ULL));
            if (!t67) {
                goto gm_lb7;
            }
            {
                void * t68 = gm_l0;
                gm_f_parse_when_stmt_a9ra0gh((void *)&gm_l10, (void *)NULL, cx, NULL, t68);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t69 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
            if (t69) {
            } else {
                memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                void * t70 = gm_f_new_qlsqbft((void *)NULL, cx, NULL, &(*(gm_tt2g4r14evejs *)(((uint8_t *)&gm_l10) + 8)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kd91nmj1ium)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tlkcd2an9gatb t71;
                memset(&t71, 0, sizeof t71);
                GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)4ULL));
                GM_ST(void *, ((uint8_t *)&t71 + 8), t70);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
                GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t71);
                goto gm_fdone;
            }
        }
gm_lb7:;
        {
            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t73 = (uint8_t)(t72 == ((uint8_t)2ULL));
            if (!t73) {
                goto gm_lb8;
            }
            uint8_t t74 = GM_LD(uint8_t, ((((uint8_t *)&gm_l6) + 8) + 0));
            uint8_t t75 = (uint8_t)(t74 == ((uint8_t)30ULL));
            if (!t75) {
                goto gm_lb8;
            }
            {
                void * t76 = gm_l0;
                gm_t1s75i08qtptd t77;
                memset(&t77, 0, sizeof t77);
                gm_f_parse_while_gvp1mcm((void *)&(*(gm_togpcjmf3fvtg *)gm_out), (void *)NULL, cx, NULL, t76, &t77);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb8:;
        {
            uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t79 = (uint8_t)(t78 == ((uint8_t)8ULL));
            if (!t79) {
                goto gm_lb9;
            }
            uint8_t t80 = GM_LD(uint8_t, ((((uint8_t *)&gm_l6) + 8) + 0));
            uint8_t t81 = (uint8_t)(t80 == ((uint8_t)66ULL));
            if (!t81) {
                goto gm_lb9;
            }
            {
                void * t82 = gm_l0;
                gm_f_parse_block_tpg3f1i((void *)&gm_l11, (void *)NULL, cx, NULL, t82);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t83 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
            if (t83) {
            } else {
                memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                gm_t79rbdv4rafe5 t84 = GM_LD(gm_t79rbdv4rafe5, (((uint8_t *)&gm_l11) + 8));
                gm_tlkcd2an9gatb t85;
                memset(&t85, 0, sizeof t85);
                GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)7ULL));
                GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t85 + 8), t84);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
                GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t85);
                goto gm_fdone;
            }
        }
gm_lb9:;
        {
            {
                {
                    uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t87 = (uint8_t)(t86 == ((uint8_t)0ULL));
                    if (!t87) {
                        goto gm_lb12;
                    }
                    goto gm_lb11;
                }
gm_lb12:;
                {
                    uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t89 = (uint8_t)(t88 == ((uint8_t)1ULL));
                    if (!t89) {
                        goto gm_lb13;
                    }
                    goto gm_lb11;
                }
gm_lb13:;
                goto gm_lb10;
            }
gm_lb11:;
            void * t90 = gm_l0;
            gm_f_parse_name_stmt_nb6mtgu((void *)&(*(gm_togpcjmf3fvtg *)gm_out), (void *)NULL, cx, NULL, t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
        }
gm_lb10:;
        {
            uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t92 = (uint8_t)(t91 == ((uint8_t)2ULL));
            if (!t92) {
                goto gm_lb14;
            }
            void * t93 = gm_l0;
            uint8_t t94 = gm_f_binding_ahead_cjedtav(t93);
            if (!t94) {
                goto gm_lb14;
            }
            {
                gm_b16_8 t95 = gm_f_empty_slice_atlcs4j();
                void * t96 = gm_l0;
                gm_f_parse_binding_ojaae7v((void *)&gm_l12, (void *)NULL, cx, NULL, t96);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t97 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
                if (t97) {
                } else {
                    memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                    ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                gm_tv2uf4leil5hq t98 = GM_LD(gm_tv2uf4leil5hq, (((uint8_t *)&gm_l12) + 8));
                gm_taiafe1jasg4m t99;
                GM_ST(gm_b16_8, ((uint8_t *)&t99 + 0), t95);
                GM_ST(gm_tv2uf4leil5hq, ((uint8_t *)&t99 + 16), t98);
                gm_tlkcd2an9gatb t100;
                memset(&t100, 0, sizeof t100);
                GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)0ULL));
                GM_ST(gm_taiafe1jasg4m, ((uint8_t *)&t100 + 8), t99);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
                GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t100);
                goto gm_fdone;
            }
        }
gm_lb14:;
        {
            {
                {
                    uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t102 = (uint8_t)(t101 == ((uint8_t)8ULL));
                    if (!t102) {
                        goto gm_lb17;
                    }
                    uint8_t t103 = GM_LD(uint8_t, ((((uint8_t *)&gm_l6) + 8) + 0));
                    uint8_t t104 = (uint8_t)(t103 == ((uint8_t)59ULL));
                    if (!t104) {
                        goto gm_lb17;
                    }
                    goto gm_lb16;
                }
gm_lb17:;
                {
                    uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t106 = (uint8_t)(t105 == ((uint8_t)8ULL));
                    if (!t106) {
                        goto gm_lb18;
                    }
                    uint8_t t107 = GM_LD(uint8_t, ((((uint8_t *)&gm_l6) + 8) + 0));
                    uint8_t t108 = (uint8_t)(t107 == ((uint8_t)46ULL));
                    if (!t108) {
                        goto gm_lb18;
                    }
                    goto gm_lb16;
                }
gm_lb18:;
                {
                    uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t110 = (uint8_t)(t109 == ((uint8_t)8ULL));
                    if (!t110) {
                        goto gm_lb19;
                    }
                    uint8_t t111 = GM_LD(uint8_t, ((((uint8_t *)&gm_l6) + 8) + 0));
                    uint8_t t112 = (uint8_t)(t111 == ((uint8_t)62ULL));
                    if (!t112) {
                        goto gm_lb19;
                    }
                    goto gm_lb16;
                }
gm_lb19:;
                {
                    uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t114 = (uint8_t)(t113 == ((uint8_t)8ULL));
                    if (!t114) {
                        goto gm_lb20;
                    }
                    uint8_t t115 = GM_LD(uint8_t, ((((uint8_t *)&gm_l6) + 8) + 0));
                    uint8_t t116 = (uint8_t)(t115 == ((uint8_t)1ULL));
                    if (!t116) {
                        goto gm_lb20;
                    }
                    goto gm_lb16;
                }
gm_lb20:;
                {
                    uint8_t t117 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t118 = (uint8_t)(t117 == ((uint8_t)3ULL));
                    if (!t118) {
                        goto gm_lb21;
                    }
                    goto gm_lb16;
                }
gm_lb21:;
                {
                    uint8_t t119 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t120 = (uint8_t)(t119 == ((uint8_t)5ULL));
                    if (!t120) {
                        goto gm_lb22;
                    }
                    goto gm_lb16;
                }
gm_lb22:;
                goto gm_lb15;
            }
gm_lb16:;
            {
                {
                    {
                        void * t121 = gm_l0;
                        gm_f_parse_let_else_e2n01r7((void *)&gm_l13, (void *)NULL, cx, NULL, t121);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t122 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
                    if (t122) {
                    } else {
                        memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                        ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    {
                        memmove(((uint8_t *)&gm_l14), (((uint8_t *)&gm_l13) + 8), 128);
                    }
                    uint8_t t123 = (uint8_t)((((uint8_t *)&gm_l14))[120] != 0);
                    if (!t123) {
                        goto gm_lb24;
                    }
                    {
                        memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l14), 120);
                    }
                    {
                        gm_tlkcd2an9gatb t124 = GM_LD(gm_tlkcd2an9gatb, ((uint8_t *)&F.l4));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
                        GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t124);
                        goto gm_fdone;
                    }
                }
gm_lb24:;
            }
gm_lb23:;
            void * t125 = gm_l0;
            gm_f_parse_expr_or_assign_btc70ah((void *)&(*(gm_togpcjmf3fvtg *)gm_out), (void *)NULL, cx, NULL, t125);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
        }
gm_lb15:;
        {
            void * t126 = gm_l0;
            gm_f_parse_expr_or_assign_btc70ah((void *)&(*(gm_togpcjmf3fvtg *)gm_out), (void *)NULL, cx, NULL, t126);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
        }
gm_lb25:;
        gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 72, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l5), 128);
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
inline __attribute__((aligned(4))) void gm_f_parse_when_stmt_a9ra0gh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_when_stmt_a9ra0gh F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    void * gm_l2; /* cond */
    GM_STACK_CHECK(&F, 872u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tghfakulimdv5 gm_l5;
    gm_toc4mrkn2e7o9 gm_l6;
    gm_t5q7g12jsm3oo gm_l7;
    gm_toc4mrkn2e7o9 gm_l8;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l1 = t3;
    {
        void * t4 = gm_l0;
        gm_tm4pc0emhrv1g t5;
        gm_f_bump_q2i40re((void *)&t5, t4);
    }
    {
        void * t6 = gm_l0;
        gm_f_parse_head_expr_6sofdhn((void *)&gm_l5, (void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t7) {
    } else {
        memset(&(*(gm_t5q7g12jsm3oo *)gm_out), 0, sizeof (*(gm_t5q7g12jsm3oo *)gm_out));
        ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t8 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l5) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t8;
    }
    {
        void * t9 = gm_l0;
        gm_f_parse_block_tpg3f1i((void *)&gm_l6, (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t10) {
    } else {
        memset(&(*(gm_t5q7g12jsm3oo *)gm_out), 0, sizeof (*(gm_t5q7g12jsm3oo *)gm_out));
        ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l6) + 8), 40);
    }
    {
        memset(&F.l4, 0, sizeof F.l4);
    }
    void * t11 = gm_l0;
    gm_t9qkh0rsooc8d t12;
    GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)6ULL));
    uint8_t t13 = gm_f_eat_kw_tvv0v3e(t11, t12);
    if (t13) {
        void * t14 = gm_l0;
        gm_t9qkh0rsooc8d t15;
        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)29ULL));
        uint8_t t16 = gm_f_at_kw_p0r3sr9(t14, t15);
        if (t16) {
            {
                void * t17 = gm_l0;
                gm_f_parse_when_stmt_a9ra0gh((void *)&gm_l7, (void *)NULL, cx, NULL, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t18 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
            if (t18) {
            } else {
                memset(&(*(gm_t5q7g12jsm3oo *)gm_out), 0, sizeof (*(gm_t5q7g12jsm3oo *)gm_out));
                ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                void * t19 = gm_f_new_qlsqbft((void *)NULL, cx, NULL, &(*(gm_tt2g4r14evejs *)(((uint8_t *)&gm_l7) + 8)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kpf1qiblr6l)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tapdr2ag17fh7 t20;
                memset(&t20, 0, sizeof t20);
                GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)1ULL));
                GM_ST(void *, ((uint8_t *)&t20 + 8), t19);
                GM_ST(uint8_t, (uint8_t *)&F.l4 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l4 + 50, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l4 + 52, 0);
                GM_ST(gm_tapdr2ag17fh7, ((uint8_t *)&F.l4), t20);
                ((uint8_t *)&F.l4)[48] = 1;
            }
        } else {
            {
                void * t21 = gm_l0;
                gm_f_parse_block_tpg3f1i((void *)&gm_l8, (void *)NULL, cx, NULL, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t22 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
            if (t22) {
            } else {
                memset(&(*(gm_t5q7g12jsm3oo *)gm_out), 0, sizeof (*(gm_t5q7g12jsm3oo *)gm_out));
                ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                gm_t79rbdv4rafe5 t23 = GM_LD(gm_t79rbdv4rafe5, (((uint8_t *)&gm_l8) + 8));
                gm_tapdr2ag17fh7 t24;
                GM_ST(uint8_t, (uint8_t *)&t24 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t24 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t24 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)0ULL));
                GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t24 + 8), t23);
                GM_ST(uint8_t, (uint8_t *)&F.l4 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l4 + 50, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l4 + 52, 0);
                GM_ST(gm_tapdr2ag17fh7, ((uint8_t *)&F.l4), t24);
                ((uint8_t *)&F.l4)[48] = 1;
            }
        }
    }
    {
        void * t25 = gm_l2;
        void * t26 = gm_l0;
        uint32_t t27 = gm_l1;
        gm_t79rbdv4rafe5 t28 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l3));
        gm_ttrm2ubqha4nn t29 = GM_LD(gm_ttrm2ubqha4nn, ((uint8_t *)&F.l4));
        gm_tl874t2atnlh3 t30 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t26, t27));
        gm_tt2g4r14evejs t31;
        GM_ST(uint32_t, (uint8_t *)&t31 + 116, 0);
        GM_ST(void *, ((uint8_t *)&t31 + 0), t25);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t31 + 8), t28);
        GM_ST(gm_ttrm2ubqha4nn, ((uint8_t *)&t31 + 48), t29);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t31 + 104), t30);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out))[0] = 0;
        GM_ST(gm_tt2g4r14evejs, ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 8), t31);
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
inline __attribute__((aligned(4))) void gm_f_parse_while_gvp1mcm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_parse_while_gvp1mcm F;
    void * gm_l0; /* p */
    gm_t08olq97rscn3 gm_l2; /* cond */
    GM_STACK_CHECK(&F, 597u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_t4jn8fl3lmk5k gm_l4;
    gm_t9qkh0rsooc8d gm_l5;
    gm_toc4mrkn2e7o9 gm_l6;
    {
        void * t2 = gm_l0;
        gm_tm4pc0emhrv1g t3;
        gm_f_bump_q2i40re((void *)&t3, t2);
    }
    {
        void * t4 = gm_l0;
        gm_f_parse_cond_6sk4htm((void *)&gm_l4, (void *)NULL, cx, NULL, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t5) {
    } else {
        memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
        ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&gm_l2), (((uint8_t *)&gm_l4) + 8), 32);
    }
    void * t6 = gm_l0;
    gm_t9qkh0rsooc8d t7 = gm_f_reject_assign_after_cond_utj4j69((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t7;
    uint8_t t8 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t8) {
    } else {
        memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
        ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t9 = gm_l0;
        gm_t1s75i08qtptd t10 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_f_parse_labeled_block_s1cpmi0((void *)&gm_l6, (void *)NULL, cx, NULL, t9, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t11 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t11) {
    } else {
        memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
        ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l6) + 8), 40);
    }
    {
        gm_t1s75i08qtptd t12 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_t08olq97rscn3 t13 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l2));
        gm_t79rbdv4rafe5 t14 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l3));
        gm_t43d6nbdfap6p t15;
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t15 + 0), t12);
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t15 + 40), t13);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t15 + 72), t14);
        gm_tlkcd2an9gatb t16;
        GM_ST(uint8_t, (uint8_t *)&t16 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t16 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t16 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)5ULL));
        GM_ST(gm_t43d6nbdfap6p, ((uint8_t *)&t16 + 8), t15);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
        GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t16);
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
inline __attribute__((aligned(4))) void gm_f_parse_with_hlmj8pt(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_parse_with_hlmj8pt F;
    void * gm_l0; /* p */
    gm_t08olq97rscn3 gm_l2; /* l */
    uint32_t gm_l3; /* start */
    void * gm_l6; /* on */
    gm_tl874t2atnlh3 gm_l8; /* whole */
    GM_STACK_CHECK(&F, 1185u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_thk954m1ol1ig gm_l9;
    gm_tghfakulimdv5 gm_l10;
    gm_tghfakulimdv5 gm_l11;
    gm_toc4mrkn2e7o9 gm_l12;
    {
        {
            uint8_t t7 = (uint8_t)((((uint8_t *)&F.l1))[32] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 32);
            uint32_t t8 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 16) + 4));
            gm_l3 = t8;
            goto gm_lb1;
        }
gm_lb2:;
        void * t9 = gm_l0;
        uint32_t t10 = gm_f_lo_fp82gt4(t9);
        gm_l3 = t10;
    }
gm_lb1:;
    {
        void * t11 = gm_l0;
        gm_tm4pc0emhrv1g t12;
        gm_f_bump_q2i40re((void *)&t12, t11);
    }
    {
        gm_trqfvmjtt4sij t13;
        gm_f_list_vp1djv1((void *)&t13, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t13;
    }
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_d51qs68((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t14;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb3;
            }
            {
                {
                    void * t15 = (void *)((uint8_t *)&F.l5);
                    void * t16 = gm_l0;
                    gm_f_parse_installs_opt_id008ej((void *)&gm_l9, (void *)NULL, cx, NULL, t16);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                    if (t17) {
                    } else {
                        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    gm_b0_1 t18 = gm_f_push_sp4rdql((void *)NULL, cx, NULL, t15, &(*(gm_th2lqbo77pvsc *)(((uint8_t *)&gm_l9) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t19 = (void *)((uint8_t *)&F.l4);
                    void * t20 = gm_l0;
                    gm_f_parse_head_expr_6sofdhn((void *)&gm_l10, (void *)NULL, cx, NULL, t20);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t21 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                    if (t21) {
                    } else {
                        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    gm_b0_1 t22 = gm_f_push_d943vgp((void *)NULL, cx, NULL, t19, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l10) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t23 = gm_l0;
                gm_t9qkh0rsooc8d t24;
                GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)57ULL));
                uint8_t t25 = gm_f_eat_qmock9g(t23, t24);
                uint8_t t26 = (uint8_t)!t25;
                if (t26) {
                    goto gm_lb3;
                }
            }
gm_lb5:;
        }
    }
gm_lb3:;
    gm_l6 = ((void *)0);
    void * t27 = gm_l0;
    gm_b16_8 t28;
    GM_ST(void *, (uint8_t *)&t28, (void *)(gm_sdl8mgtvebfcs));
    GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(2));
    uint8_t t29 = gm_f_at_word_18dnh5f(t27, t28);
    if (t29) {
        {
            void * t30 = gm_l0;
            gm_tm4pc0emhrv1g t31;
            gm_f_bump_q2i40re((void *)&t31, t30);
        }
        {
            void * t32 = gm_l0;
            gm_f_parse_head_expr_6sofdhn((void *)&gm_l11, (void *)NULL, cx, NULL, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t33 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
        if (t33) {
        } else {
            memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
            ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t34 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l11) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t34;
        }
    }
    {
        void * t35 = gm_l0;
        gm_t1s75i08qtptd t36 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_f_parse_labeled_block_s1cpmi0((void *)&gm_l12, (void *)NULL, cx, NULL, t35, &t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t37 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t37) {
    } else {
        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l7), (((uint8_t *)&gm_l12) + 8), 40);
    }
    void * t38 = gm_l0;
    uint32_t t39 = gm_l3;
    gm_tl874t2atnlh3 t40 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t38, t39));
    gm_l8 = t40;
    {
        void * t41 = gm_l0;
        gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        void * t44 = gm_l6;
        gm_tl874t2atnlh3 t45 = gm_l8;
        gm_t1s75i08qtptd t46 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_t79rbdv4rafe5 t47 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l7));
        gm_t7tp6v3a0729r t48;
        GM_ST(uint32_t, (uint8_t *)&t48 + 132, 0);
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t48 + 0), t46);
        GM_ST(gm_b16_8, ((uint8_t *)&t48 + 40), t42);
        GM_ST(gm_b16_8, ((uint8_t *)&t48 + 56), t43);
        GM_ST(void *, ((uint8_t *)&t48 + 72), t44);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t48 + 80), t47);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t48 + 120), t45);
        void * t49 = gm_f_new_7hdc0s2((void *)NULL, cx, NULL, &t48, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kobp599b5f0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t50 = gm_l8;
        gm_tkb7965eurue0 t51;
        memset(&t51, 0, sizeof t51);
        GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)43ULL));
        GM_ST(void *, ((uint8_t *)&t51 + 8), t49);
        gm_tjvju1g01nmsh t52;
        gm_f_mk_expr_53qj7nd((void *)&t52, t41, &t51, GM_CONV(gm_cseahvg8v7p0vs, t50));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 0;
        GM_ST(gm_tjvju1g01nmsh, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), t52);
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
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_reject_assign_after_cond_utj4j69(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_reject_assign_after_cond_utj4j69 F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
    GM_STACK_CHECK(&F, 327u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)22ULL));
    uint8_t t4 = gm_f_at_54906rm(t2, t3);
    uint8_t t5 = (uint8_t)!t4;
    if (t5) {
        gm_t9qkh0rsooc8d t6;
        ((uint8_t *)&t6)[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&t6 + 1), GM_ZERO(gm_b0_1));
        F.ret = t6;
        goto gm_fret;
    }
    void * t7 = gm_l0;
    gm_tl874t2atnlh3 t8 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t7));
    gm_l1 = t8;
    {
        gm_tl874t2atnlh3 t9 = gm_l1;
        gm_b16_8 t10;
        GM_ST(void *, (uint8_t *)&t10, (void *)(gm_s7rk1k9jrjscv));
        GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(80));
        gm_t4gut2c9fj1kt t11;
        gm_f_error_s6hn871((void *)&t11, (void *)NULL, cx, NULL, t9, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t11;
    }
    void * t12 = (void *)((uint8_t *)&F.l2);
    gm_b16_8 t13;
    GM_ST(void *, (uint8_t *)&t13, (void *)(gm_s2fp7iapio2lo));
    GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(10));
    gm_tl874t2atnlh3 t14 = gm_l1;
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sgpdmvc9s0d2p));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(2));
    gm_b0_1 t16 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t12, t13, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t17 = gm_l0;
        gm_b0_1 t18 = gm_f_fail_diag_u0q4kp3((void *)NULL, cx, NULL, t17, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_t9qkh0rsooc8d t19;
    ((uint8_t *)&t19)[0] = 1;
    GM_ST(gm_b0_1, ((uint8_t *)&t19 + 1), GM_ZERO(gm_b0_1));
    F.ret = t19;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_typed_const_2a0dvl9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tl874t2atnlh3 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_report_typed_const_2a0dvl9 F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* name */
    gm_tl874t2atnlh3 gm_l2; /* ty */
    gm_tl874t2atnlh3 gm_l3; /* init */
    GM_STACK_CHECK(&F, 624u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        gm_tl874t2atnlh3 t2 = gm_l1;
        gm_tl874t2atnlh3 t3 = gm_l3;
        gm_tl874t2atnlh3 t4 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t2), GM_CONV(gm_cseahvg8v7p0vs, t3)));
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sqqchbbg20g4j));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(94));
        gm_t4gut2c9fj1kt t6;
        gm_f_error_s6hn871((void *)&t6, (void *)NULL, cx, NULL, t4, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t6;
    }
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_jekodor((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t7;
    }
    {
        void * t8 = (void *)((uint8_t *)&F.l5);
        uint32_t t9 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
        uint32_t t11 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
        gm_tl874t2atnlh3 t12;
        GM_ST(uint32_t, ((uint8_t *)&t12 + 0), t9);
        GM_ST(uint32_t, ((uint8_t *)&t12 + 4), t10);
        GM_ST(uint32_t, ((uint8_t *)&t12 + 8), t11);
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_s2urait735ofq));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(4));
        gm_tbgd14esf0jvi t14;
        GM_ST(uint32_t, (uint8_t *)&t14 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t14 + 0), t12);
        GM_ST(gm_b16_8, ((uint8_t *)&t14 + 16), t13);
        gm_b0_1 t15 = gm_f_push_k96mobn((void *)NULL, cx, NULL, t8, &t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t16 = (void *)((uint8_t *)&F.l5);
        uint32_t t17 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        uint32_t t18 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 4));
        gm_tl874t2atnlh3 t20;
        GM_ST(uint32_t, ((uint8_t *)&t20 + 0), t17);
        GM_ST(uint32_t, ((uint8_t *)&t20 + 4), t18);
        GM_ST(uint32_t, ((uint8_t *)&t20 + 8), t19);
        gm_b16_8 t21;
        GM_ST(void *, (uint8_t *)&t21, (void *)(gm_smooaouqmm8dj));
        GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(1));
        gm_tbgd14esf0jvi t22;
        GM_ST(uint32_t, (uint8_t *)&t22 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t22 + 0), t20);
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 16), t21);
        gm_b0_1 t23 = gm_f_push_k96mobn((void *)NULL, cx, NULL, t16, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t24 = (void *)((uint8_t *)&F.l5);
        uint32_t t25 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 8));
        uint32_t t27 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 8));
        gm_tl874t2atnlh3 t28;
        GM_ST(uint32_t, ((uint8_t *)&t28 + 0), t25);
        GM_ST(uint32_t, ((uint8_t *)&t28 + 4), t26);
        GM_ST(uint32_t, ((uint8_t *)&t28 + 8), t27);
        gm_b16_8 t29;
        GM_ST(void *, (uint8_t *)&t29, (void *)(gm_s1asl1e1tvb0k));
        GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(1));
        gm_tbgd14esf0jvi t30;
        GM_ST(uint32_t, (uint8_t *)&t30 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t30 + 0), t28);
        GM_ST(gm_b16_8, ((uint8_t *)&t30 + 16), t29);
        gm_b0_1 t31 = gm_f_push_k96mobn((void *)NULL, cx, NULL, t24, &t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t32 = (void *)((uint8_t *)&F.l4);
    gm_b16_8 t33;
    GM_ST(void *, (uint8_t *)&t33, (void *)(gm_srtg8phk0usu8));
    GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(17));
    gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
    gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
    gm_b0_1 t36 = gm_f_add_fix_edits_em0b48a((void *)NULL, cx, NULL, t32, t33, t35);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t37 = gm_l0;
        gm_b0_1 t38 = gm_f_report_diag_big1nsf((void *)NULL, cx, NULL, t37, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l4)));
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
