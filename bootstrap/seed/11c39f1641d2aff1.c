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
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
typedef struct { gm_ttggq7ng4kp3p f0; uint8_t f1; uint8_t pe[7]; } gm_t3iij9q7ksg41;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
_Static_assert(sizeof(gm_t66j1im9ip128) == 32 && _Alignof(gm_t66j1im9ip128) == 8 && offsetof(gm_t66j1im9ip128, f0) == 0 && offsetof(gm_t66j1im9ip128, f1) == 8 && offsetof(gm_t66j1im9ip128, f2) == 16 && offsetof(gm_t66j1im9ip128, f3) == 24, "layout of `(types: usize, values: usize, fns: usize, consts: usize)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; } f1; } gm_t8588ma2cr9d7;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { gm_tmn7n0n9raou5 f0; void * f1; } gm_t8jsc4n9vp2ib;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta612fil812pm) == 24 && _Alignof(gm_ta612fil812pm) == 8 && offsetof(gm_ta612fil812pm, f0) == 0 && offsetof(gm_ta612fil812pm, f1) == 8 && offsetof(gm_ta612fil812pm, f2) == 16, "layout of `(is_and: bool, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tbbqefuhv2r8h) == 24 && _Alignof(gm_tbbqefuhv2r8h) == 8 && offsetof(gm_tbbqefuhv2r8h, f0) == 0 && offsetof(gm_tbbqefuhv2r8h, f1) == 8 && offsetof(gm_tbbqefuhv2r8h, f2) == 16, "layout of `Arm`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tbgd14esf0jvi;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_t66j1im9ip128 f0; uint8_t f1; uint8_t pe[7]; } gm_td8hfgklo8dil;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tep2drsl9408b;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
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
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; } gm_tplpbqf3duvn3;
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_ts78ca2amthgu;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_b16_8 v1; } f1; } gm_tvbp5g7fh5fh0;
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `([]u8, string, string, string)`");
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3iij9q7ksg41) == 24 && _Alignof(gm_t3iij9q7ksg41) == 8 && offsetof(gm_t3iij9q7ksg41, f0) == 0 && offsetof(gm_t3iij9q7ksg41, f1) == 16, "layout of `?ChainLink`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t8588ma2cr9d7) == 12 && _Alignof(gm_t8588ma2cr9d7) == 4 && offsetof(gm_t8588ma2cr9d7, f0) == 0 && offsetof(gm_t8588ma2cr9d7, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { gm_t8588ma2cr9d7 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_t9q8lhljes74c;
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
_Static_assert(sizeof(gm_td8hfgklo8dil) == 40 && _Alignof(gm_td8hfgklo8dil) == 8 && offsetof(gm_td8hfgklo8dil, f0) == 0 && offsetof(gm_td8hfgklo8dil, f1) == 32, "layout of `?(types: usize, values: usize, fns: usize, consts: usize)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
typedef struct { gm_tep2drsl9408b f0; uint8_t f1; uint8_t pe[7]; } gm_tdlpv0q69lov1;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tep2drsl9408b) == 24 && _Alignof(gm_tep2drsl9408b) == 8 && offsetof(gm_tep2drsl9408b, f0) == 0 && offsetof(gm_tep2drsl9408b, f1) == 16, "layout of `(addr: string, t: Ty)`");
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
typedef struct { gm_b16_8 f0; gm_trqfvmjtt4sij f1; } gm_tl7hpf5nlilqq;
_Static_assert(sizeof(gm_tlr9dp305htm7) == 24 && _Alignof(gm_tlr9dp305htm7) == 8 && offsetof(gm_tlr9dp305htm7, f0) == 0 && offsetof(gm_tlr9dp305htm7, f1) == 8, "layout of `CondPart`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tplpbqf3duvn3) == 8 && _Alignof(gm_tplpbqf3duvn3) == 4 && offsetof(gm_tplpbqf3duvn3, f0) == 0 && offsetof(gm_tplpbqf3duvn3, f1) == 4, "layout of `WithSlot`");
typedef struct { gm_trqfvmjtt4sij f0; uint8_t f1; uint8_t pe[7]; } gm_tqetrgo0q24b5;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_ts78ca2amthgu) == 40 && _Alignof(gm_ts78ca2amthgu) == 8 && offsetof(gm_ts78ca2amthgu, f0) == 0 && offsetof(gm_ts78ca2amthgu, f1) == 8 && offsetof(gm_ts78ca2amthgu, f2) == 24, "layout of `(ty: Ty, name: string, span: Span)`");
_Static_assert(sizeof(gm_tvbp5g7fh5fh0) == 24 && _Alignof(gm_tvbp5g7fh5fh0) == 8 && offsetof(gm_tvbp5g7fh5fh0, f0) == 0 && offsetof(gm_tvbp5g7fh5fh0, f1) == 8, "layout of `LiftResult`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; uint32_t v17; gm_tnpifv20irnph v18; uint32_t v19; } f1; } gm_t53at80pfdus3;
typedef struct { gm_tbci5ospk5nnn f0; gm_tbci5ospk5nnn f1; uint8_t f2; uint8_t pe[7]; } gm_t59juu943t8sl;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t9q8lhljes74c) == 32 && _Alignof(gm_t9q8lhljes74c) == 8 && offsetof(gm_t9q8lhljes74c, f0) == 0 && offsetof(gm_t9q8lhljes74c, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_b16_8 f0; gm_tkn42u7na3t81 f1; gm_tbci5ospk5nnn f2; } gm_tckdobunaulee;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tdlpv0q69lov1) == 32 && _Alignof(gm_tdlpv0q69lov1) == 8 && offsetof(gm_tdlpv0q69lov1, f0) == 0 && offsetof(gm_tdlpv0q69lov1, f1) == 24, "layout of `?(variants: []VariantDef, tag: Ty)`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tl7hpf5nlilqq) == 56 && _Alignof(gm_tl7hpf5nlilqq) == 8 && offsetof(gm_tl7hpf5nlilqq, f0) == 0 && offsetof(gm_tl7hpf5nlilqq, f1) == 16, "layout of `Fix`");
typedef struct { gm_tbci5ospk5nnn f0; gm_tbci5ospk5nnn f1; } gm_tngtuiuskn938;
_Static_assert(sizeof(gm_tqetrgo0q24b5) == 48 && _Alignof(gm_tqetrgo0q24b5) == 8 && offsetof(gm_tqetrgo0q24b5, f0) == 0 && offsetof(gm_tqetrgo0q24b5, f1) == 40, "layout of `?List(usize)`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
typedef struct { uint64_t f0; gm_tckdobunaulee f1; } gm_t3l8idb2m6c1r;
_Static_assert(sizeof(gm_t53at80pfdus3) == 56 && _Alignof(gm_t53at80pfdus3) == 8 && offsetof(gm_t53at80pfdus3, f0) == 0 && offsetof(gm_t53at80pfdus3, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_t59juu943t8sl) == 104 && _Alignof(gm_t59juu943t8sl) == 8 && offsetof(gm_t59juu943t8sl, f0) == 0 && offsetof(gm_t59juu943t8sl, f1) == 48 && offsetof(gm_t59juu943t8sl, f2) == 96, "layout of `(lo: Int, hi: Int, inclusive: bool)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; void * v1; gm_t59juu943t8sl v2; void * v3; void * v4; void * v5; gm_ttggq7ng4kp3p v6; gm_b16_8 v7; gm_b16_8 v8; } f1; } gm_tb38v5s9j1r32;
_Static_assert(sizeof(gm_tckdobunaulee) == 72 && _Alignof(gm_tckdobunaulee) == 8 && offsetof(gm_tckdobunaulee, f0) == 0 && offsetof(gm_tckdobunaulee, f1) == 16 && offsetof(gm_tckdobunaulee, f2) == 24, "layout of `VariantDef`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; gm_tngtuiuskn938 v1; uint8_t v2; } f1; } gm_tkhefsnf04npe;
_Static_assert(sizeof(gm_tngtuiuskn938) == 96 && _Alignof(gm_tngtuiuskn938) == 8 && offsetof(gm_tngtuiuskn938, f0) == 0 && offsetof(gm_tngtuiuskn938, f1) == 48, "layout of `Rat`");
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
_Static_assert(sizeof(gm_t3l8idb2m6c1r) == 80 && _Alignof(gm_t3l8idb2m6c1r) == 8 && offsetof(gm_t3l8idb2m6c1r, f0) == 0 && offsetof(gm_t3l8idb2m6c1r, f1) == 8, "layout of `(i: usize, x: VariantDef)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tkhefsnf04npe v1; uint32_t v2; gm_ts78ca2amthgu v3; gm_t88rcucg1b7uk v4; } f1; } gm_ta6d02vm4prht;
_Static_assert(sizeof(gm_tb38v5s9j1r32) == 112 && _Alignof(gm_tb38v5s9j1r32) == 8 && offsetof(gm_tb38v5s9j1r32, f0) == 0 && offsetof(gm_tb38v5s9j1r32, f1) == 8, "layout of `PatKind`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tb38v5s9j1r32 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tc9qv69frb08e;
_Static_assert(sizeof(gm_tkhefsnf04npe) == 104 && _Alignof(gm_tkhefsnf04npe) == 8 && offsetof(gm_tkhefsnf04npe, f0) == 0 && offsetof(gm_tkhefsnf04npe, f1) == 8, "layout of `Untyped`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tkn42u7na3t81 v8; gm_t88rcucg1b7uk v9; gm_t3rcjibl8kkg4 v10; gm_t08olq97rscn3 v11; uint32_t v12; gm_tcc1rq4n1avb2 v13; gm_t3877pk7lv748 v14; void * v15; gm_tbl8il92l97ut v16; gm_tlcl4u558l6p5 v17; gm_tao63pk3r18v5 v18; void * v19; void * v20; void * v21; void * v22; uint32_t v23; uint32_t v24; uint32_t v25; gm_t8ghgl2jj0qha v26; gm_trl9d7m1k5lbd v27; gm_ta612fil812pm v28; gm_t8jsc4n9vp2ib v29; gm_t9q8lhljes74c v30; gm_to76jli3bqddq v31; gm_b16_8 v32; gm_b16_8 v33; void * v34; gm_ttggq7ng4kp3p v35; void * v36; gm_tsplfr33dsvji v37; gm_t3dcoc7077t1q v38; gm_t083kd7b1kkag v39; gm_tlcl4u558l6p5 v40; gm_tkaapcii86udk v41; gm_tlcl4u558l6p5 v42; void * v43; gm_trl2khmuphncd v44; gm_t710lsrq1m8gk v45; gm_teo9d4mncjfdu v46; gm_te9hrk0u35rev v47; gm_ttggq7ng4kp3p v48; void * v49; gm_t3mf58gv9kf3n v50; void * v51; void * v52; void * v53; void * v54; gm_tandvbt63uk7n v55; gm_t710lsrq1m8gk v56; } f1; } gm_tmun1frmr8p8u;
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
_Static_assert(sizeof(gm_ta6d02vm4prht) == 112 && _Alignof(gm_ta6d02vm4prht) == 8 && offsetof(gm_ta6d02vm4prht, f0) == 0 && offsetof(gm_ta6d02vm4prht, f1) == 8, "layout of `LocalBinding`");
_Static_assert(sizeof(gm_tc9qv69frb08e) == 136 && _Alignof(gm_tc9qv69frb08e) == 8 && offsetof(gm_tc9qv69frb08e, f0) == 0 && offsetof(gm_tc9qv69frb08e, f1) == 8 && offsetof(gm_tc9qv69frb08e, f2) == 120, "layout of `Pat`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tmun1frmr8p8u f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_th7vjdre624ls;
_Static_assert(sizeof(gm_tmun1frmr8p8u) == 64 && _Alignof(gm_tmun1frmr8p8u) == 8 && offsetof(gm_tmun1frmr8p8u, f0) == 0 && offsetof(gm_tmun1frmr8p8u, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_th7vjdre624ls) == 88 && _Alignof(gm_th7vjdre624ls) == 8 && offsetof(gm_th7vjdre624ls, f0) == 0 && offsetof(gm_th7vjdre624ls, f1) == 8 && offsetof(gm_th7vjdre624ls, f2) == 72, "layout of `Expr`");
struct gm_fr_add_fix_edits_em0b48a {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* l */
    gm_b0_1 ret;
};
struct gm_fr_and_expr_4slhu5g {
    gm_frame h;
    gm_t1s75i08qtptd l2; /* capture */
    gm_trqfvmjtt4sij l19; /* arms */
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
struct gm_fr_else_after_error_349u6it {
    gm_frame h;
    gm_t1s75i08qtptd l1; /* capture */
    gm_b0_1 ret;
};
struct gm_fr_else_checked_gc4bp0b {
    gm_frame h;
    gm_t1s75i08qtptd l3; /* capture */
    gm_t4gut2c9fj1kt l16; /* d */
    void * ret;
};
struct gm_fr_else_expr_5lgn2qp {
    gm_frame h;
    gm_t1s75i08qtptd l2; /* capture */
    void * ret;
};
struct gm_fr_else_join_ri264ji {
    gm_frame h;
    gm_tkn42u7na3t81 ret;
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
struct gm_fr_empty_slice_atsvnjv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dgpnm3t {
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
struct gm_fr_empty_slice_lmbdkhb_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s801pu6 {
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
struct gm_fr_extend_1eek7pr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_file_o15fqku {
    gm_frame h;
    void * ret;
};
struct gm_fr_format_1nk8evq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_1q0n8v4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_1sb7r5j {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_2k0r6pc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_6751c4u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_6lpj98r {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_92pkafs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9811271 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_avnkm9g {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_cgn9ilb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_e79cvtl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_fl4q4sd {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ooibcq2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_orf53np {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pev5add {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_r9ucmbl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_rtpvufd {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_tbh8ctu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_uko5ljl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_voqg5cl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_has_infer_3o82a0b {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_revised_rat58ej {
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
struct gm_fr_lift_variant_ptko7np {
    gm_frame h;
    gm_tckdobunaulee l9; /* v */
    gm_tvbp5g7fh5fh0 ret;
};
struct gm_fr_list_58nr42v_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_dktpmml {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_jekodor {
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
struct gm_fr_make_err_expr_6arm2q7 {
    gm_frame h;
    void * ret;
};
struct gm_fr_mentions_error_37knu7r {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_mk_9bc97fd {
    gm_frame h;
    gm_tmun1frmr8p8u l1; /* kind */
    void * ret;
};
struct gm_fr_mk_pat_hr2l6c4 {
    gm_frame h;
    gm_tb38v5s9j1r32 l1; /* kind */
    void * ret;
};
struct gm_fr_opt_chain_mvq5hci {
    gm_frame h;
    gm_trqfvmjtt4sij l6; /* links */
    gm_t53at80pfdus3 l14; /* x */
    gm_trqfvmjtt4sij l17; /* cond */
    void * ret;
};
struct gm_fr_opt_link_hifqrcf {
    gm_frame h;
    void * ret;
};
struct gm_fr_optional_rh6okj3 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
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
struct gm_fr_pop_f5aeunc {
    gm_frame h;
    gm_t3iij9q7ksg41 ret;
};
struct gm_fr_pop_scope_g5j7o4e {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_0o3323p {
    gm_frame h;
    gm_tl7hpf5nlilqq l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_7m9fr84 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_bpovr2k_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_eb7kbhp_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_k96mobn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_4bta8ne_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_58vn30g {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h9tbucc_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_najgcks {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_urfcki5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_restore_scope_edqq1v8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_result_o9ras10 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_revised_2tejg5u {
    gm_frame h;
    uint8_t ret;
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
struct gm_fr_try_expr_ntgm5mj {
    gm_frame h;
    gm_t4gut2c9fj1kt l16; /* d */
    gm_t4gut2c9fj1kt l17; /* d */
    gm_trqfvmjtt4sij l18; /* edits */
    void * ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unit_ohk62mc {
    gm_frame h;
    void * ret;
};
struct gm_fr_unsupported_r3r7qdh {
    gm_frame h;
    void * ret;
};
struct gm_fr_unsupported_t7lgvp9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_unwrap_ovlpn3r {
    gm_frame h;
    gm_t4gut2c9fj1kt l8; /* d */
    gm_t4gut2c9fj1kt l11; /* d */
    void * ret;
};
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eqs65r2l0loh(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_edits_em0b48a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_adds_const_e6d4bkb(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) void * gm_f_and_expr_4slhu5g(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_fn_clause_exit_5an7bnc(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_3l5mhoj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_else_after_error_349u6it(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_else_checked_gc4bp0b(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, const void * a3, void * a4, gm_tkn42u7na3t81 a5, gm_tl874t2atnlh3 a6);
inline __attribute__((aligned(4))) void * gm_f_else_expr_5lgn2qp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3, gm_tkn42u7na3t81 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_else_join_ri264ji(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3v2gjd4_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_atsvnjv(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dgpnm3t(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lmbdkhb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s801pu6(void);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_1eek7pr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1nk8evq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1q0n8v4(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1sb7r5j(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2k0r6pc(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6751c4u(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6lpj98r(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_92pkafs(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9811271(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_avnkm9g(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cgn9ilb(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e79cvtl(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fl4q4sd(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ooibcq2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_orf53np(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pev5add(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r9ucmbl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rtpvufd(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tbh8ctu(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uko5ljl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_voqg5cl(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_has_infer_3o82a0b(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_revised_rat58ej(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_n83ttnb(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_lift_variant_ptko7np(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_list_58nr42v_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_dktpmml(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jekodor(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void * gm_f_make_err_expr_6arm2q7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) uint8_t gm_f_mentions_error_37knu7r(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_migrate_l0jtj2l(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_pat_hr2l6c4(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_new_1b2khgi(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_new_local_003h9es(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_opt_chain_mvq5hci(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_opt_link_hifqrcf(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_optional_rh6okj3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_t9805qtonbsag gm_f_pop_570g79n(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_8sodrk9(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_dt2bd2s(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_f5aeunc(void *gm_out, void * a0);
inline __attribute__((aligned(4))) void gm_f_pop_scope_g5j7o4e(void * a0);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7m9fr84(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ttggq7ng4kp3p a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bpovr2k_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_eb7kbhp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k96mobn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_scope_mu7j3lg(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4bta8ne_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h9tbucc_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_najgcks(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_restore_scope_edqq1v8(void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_result_o9ras10(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_tplpbqf3duvn3 gm_f_return_target_ijqt4mp(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_revised_2tejg5u(void * a0, gm_cseahvg8v7p0vs a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_shallow_8ur803a(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_spreads_ab0i9cv(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) void gm_f_steps_for_768gb3b(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3);
inline __attribute__((aligned(4))) void gm_f_truncate_7r782uc(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_daelje0(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_dsb08pk(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_upeumbt(void * a0, uint64_t a1);
__attribute__((aligned(4))) void * gm_f_try_expr_ntgm5mj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_union_variants_a7khaqp(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void * gm_f_unit_ohk62mc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) void * gm_f_unsupported_r3r7qdh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unsupported_t7lgvp9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void * gm_f_unwrap_ovlpn3r(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
extern uint8_t gm_c3t36dlh4g5[16] __attribute__((aligned(8)));
extern uint8_t gm_k16cm0fk4h4[40] __attribute__((aligned(8)));
extern uint8_t gm_kqo3mlkd8q1[40] __attribute__((aligned(8)));
extern const uint8_t gm_s119p224c1b50[41];
extern const uint8_t gm_s1asl1e1tvb0k[2];
extern const uint8_t gm_s21284p79u3jq[14];
extern const uint8_t gm_s23siujajsn8e[111];
extern const uint8_t gm_s2lkj0o284c6i[105];
extern const uint8_t gm_s3l9vh8s8h1c1[54];
extern const uint8_t gm_s4fd35uidvgkn[4];
extern const uint8_t gm_s4gldpmuflb7c[56];
extern const uint8_t gm_s5oh303uim2al[161];
extern const uint8_t gm_s9es2tos1bhfp[5];
extern const uint8_t gm_sc30ktgbs45q0[4];
extern const uint8_t gm_sc8srtibsqu3o[8];
extern const uint8_t gm_sd595do4sjvna[11];
extern const uint8_t gm_sduaucpbcr6v5[69];
extern const uint8_t gm_se9v4jdiurd9j[90];
extern const uint8_t gm_segrf6njnsvht[69];
extern const uint8_t gm_sf50oc24o4dhk[11];
extern const uint8_t gm_sf51sbqtper4f[74];
extern const uint8_t gm_sf9a2kg3eo1gs[2];
extern const uint8_t gm_sfl33ctafi3me[84];
extern const uint8_t gm_sfqk3rro4g7t0[2];
extern const uint8_t gm_sgniqritlkeqk[97];
extern const uint8_t gm_sheqjgm1fdup9[9];
extern const uint8_t gm_sig8ahbvm8eb8[10];
extern const uint8_t gm_slc431uh74oq9[65];
extern const uint8_t gm_slv0rdrsocvrt[111];
extern const uint8_t gm_sm9s18g031hkb[13];
extern const uint8_t gm_smjdj58df6igl[8];
extern const uint8_t gm_smokc2bumuuvb[124];
extern const uint8_t gm_so2j8r2oe2a20[41];
extern const uint8_t gm_solguqm0afvc4[44];
extern const uint8_t gm_sp31upgdgohve[61];
extern const uint8_t gm_spi47lg4tr80j[3];
extern const uint8_t gm_spvoahqrh061c[12];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr6i6ans386ga[45];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src2955num0q9tm[];
extern const char gm_src2ah81i3aa8hm[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcv1nri2247d2r[];
extern const uint8_t gm_ss0dcgv0pfjfo[99];
extern const uint8_t gm_stlerk295th91[54];
extern const uint8_t gm_stvgh52bfcgit[52];
extern const uint8_t gm_sv37ng458lg2i[50];
extern const gm_tmpl gm_tpl2uu4ef14g5op;
extern const gm_tmpl gm_tpl3ec7hs9olnns;
extern const gm_tmpl gm_tpl4ekbtaibmbs7;
extern const gm_tmpl gm_tpl5s695n3t9b4u;
extern const gm_tmpl gm_tpl7uuevfg2pj42;
extern const gm_tmpl gm_tpl9tc0m8fi3g9d;
extern const gm_tmpl gm_tplc90dj04km0n5;
extern const gm_tmpl gm_tplcu4ag9i144bg;
extern const gm_tmpl gm_tple377dkn6pj7u;
extern const gm_tmpl gm_tplh44tsrebev3j;
extern const gm_tmpl gm_tplh78gsuiavvas;
extern const gm_tmpl gm_tplil6o6972shi7;
extern const gm_tmpl gm_tpliqop9b6n8puu;
extern const gm_tmpl gm_tplk6g6bjh5rkat;
extern const gm_tmpl gm_tpll8q455cp9mhi;
extern const gm_tmpl gm_tplphhek0ftk4l3;
extern const gm_tmpl gm_tplr6gpvg4qprtn;
extern const gm_tmpl gm_tpls7kn7htisa6n;
extern const gm_tmpl gm_tplv6hfdimg8nh2;
extern const gm_tmpl gm_tplvr2svsuoamkt;
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eqs65r2l0loh(const uint8_t *a, const uint8_t *b) {
    if (a[4] != b[4]) return false;
    return !a[4] || gm_eq9m6mvtmgde(a, b);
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
inline __attribute__((aligned(4))) void * gm_f_else_expr_5lgn2qp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3, gm_tkn42u7na3t81 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_else_expr_5lgn2qp F;
    void * gm_l0; /* cx */
    void * gm_l1; /* lhs */
    void * gm_l3; /* rhs */
    gm_tkn42u7na3t81 gm_l4; /* expect */
    gm_tl874t2atnlh3 gm_l5; /* span */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = gm_l1;
    gm_tkn42u7na3t81 t5;
    memset(&t5, 0, sizeof t5);
    void * t6 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t7 = gm_l1;
    void * t8 = gm_l3;
    gm_tkn42u7na3t81 t9 = gm_l4;
    gm_tl874t2atnlh3 t10 = gm_l5;
    void * t11 = gm_f_else_checked_gc4bp0b((void *)NULL, cx, NULL, t2, t6, t7, &(*(gm_t1s75i08qtptd *)((uint8_t *)a2)), t8, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t11;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_atsvnjv(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_atsvnjv F;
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 697, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 697, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 697, 10);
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
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_file_o15fqku F;
    void * gm_l0; /* sm */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srcv1nri2247d2r, 89, 75);
    void * t6 = (void *)(((uint8_t *)t3) + (uintptr_t)t5 * 80);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1nk8evq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_1nk8evq F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_se9v4jdiurd9j));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(89));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplv6hfdimg8nh2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1q0n8v4(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_1q0n8v4 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ss0dcgv0pfjfo));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(98));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplphhek0ftk4l3), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1sb7r5j(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_1sb7r5j F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s119p224c1b50));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(40));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplcu4ag9i144bg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2k0r6pc(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_2k0r6pc F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sfl33ctafi3me));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(83));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl7uuevfg2pj42), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6751c4u(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_6751c4u F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_so2j8r2oe2a20));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(40));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5s695n3t9b4u), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6lpj98r(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_6lpj98r F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sp31upgdgohve));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(60));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplh44tsrebev3j), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_92pkafs(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_92pkafs F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_slc431uh74oq9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(64));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplvr2svsuoamkt), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9811271(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9811271 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sduaucpbcr6v5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(68));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tple377dkn6pj7u), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_avnkm9g(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_avnkm9g F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_solguqm0afvc4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(43));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpls7kn7htisa6n), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cgn9ilb(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_cgn9ilb F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smokc2bumuuvb));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(123));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl3ec7hs9olnns), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e79cvtl(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_e79cvtl F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sig8ahbvm8eb8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpll8q455cp9mhi), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fl4q4sd(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_fl4q4sd F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_segrf6njnsvht));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(68));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplc90dj04km0n5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ooibcq2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ooibcq2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sf50oc24o4dhk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk6g6bjh5rkat), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_orf53np(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_orf53np F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3l9vh8s8h1c1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(53));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplh78gsuiavvas), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pev5add(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pev5add F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5oh303uim2al));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(160));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl2uu4ef14g5op), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r9ucmbl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_r9ucmbl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stlerk295th91));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(53));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4ekbtaibmbs7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rtpvufd(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_rtpvufd F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sgniqritlkeqk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(96));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpliqop9b6n8puu), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tbh8ctu(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_tbh8ctu F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2lkj0o284c6i));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(104));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplr6gpvg4qprtn), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uko5ljl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_uko5ljl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4gldpmuflb7c));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(55));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplil6o6972shi7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_voqg5cl(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_voqg5cl F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sf51sbqtper4f));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(73));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl9tc0m8fi3g9d), t2);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_revised_rat58ej(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_revised_rat58ej F;
    void * gm_l0; /* sm */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 74u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    uint32_t t2 = gm_l1;
    uint64_t t3 = (uint64_t)t2;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 8));
    uint8_t t6 = (t3 < t5);
    if (t6) {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint32_t t10 = gm_l1;
        if ((uintptr_t)t10 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t10, t9, gm_srcv1nri2247d2r, 86, 96);
        uint8_t t11 = GM_LD(uint8_t, ((((uint8_t *)t8) + (uintptr_t)t10 * 80) + 73));
        gm_l2 = t11;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t12 = gm_l2;
    F.ret = t12;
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
inline __attribute__((aligned(4))) void gm_f_list_dktpmml(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_dktpmml F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_atsvnjv();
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
inline __attribute__((aligned(4))) uint8_t gm_f_mentions_error_37knu7r(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mentions_error_37knu7r F;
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
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 255, 62);
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t3) + (uintptr_t)t5 * 1));
    uint8_t t7 = (uint8_t)(t6 & ((uint8_t)4ULL));
    uint8_t t8 = (!(t7 == ((uint8_t)0ULL)));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
inline __attribute__((aligned(4))) void * gm_f_mk_pat_hr2l6c4(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_mk_pat_hr2l6c4 F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 304u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l2;
    gm_tb38v5s9j1r32 t4 = GM_LD(gm_tb38v5s9j1r32, ((uint8_t *)&F.l1));
    gm_tc9qv69frb08e t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 132, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_tb38v5s9j1r32, ((uint8_t *)&t5 + 8), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 120), t3);
    void * t6 = gm_f_new_1b2khgi((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k16cm0fk4h4)));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_optional_rh6okj3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_optional_rh6okj3 F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* inner */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_t53at80pfdus3 t4;
    memset(&t4, 0, sizeof t4);
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)13ULL));
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t4 + 8), t3);
    gm_t88rcucg1b7uk t5 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t4);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_f5aeunc(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_f5aeunc F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    gm_ttggq7ng4kp3p gm_l2; /* x */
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
        memset(&(*(gm_t3iij9q7ksg41 *)gm_out), 0, sizeof (*(gm_t3iij9q7ksg41 *)gm_out));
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
    gm_ttggq7ng4kp3p t13 = GM_LD(gm_ttggq7ng4kp3p, (((uint8_t *)t7) + (uintptr_t)t12 * 16));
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
    gm_ttggq7ng4kp3p t26 = gm_l2;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_t3iij9q7ksg41 *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_t3iij9q7ksg41 *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t3iij9q7ksg41 *)gm_out) + 20, 0);
    GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&(*(gm_t3iij9q7ksg41 *)gm_out)), t26);
    ((uint8_t *)&(*(gm_t3iij9q7ksg41 *)gm_out))[16] = 1;
    goto gm_fdone;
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
    void * t8 = (void *)(((uint8_t *)t7) + 712);
    gm_t9805qtonbsag t9 = gm_f_pop_570g79n(t8);
    {
        {
            {
                void * t10 = gm_l0;
                void * t11 = (void *)(((uint8_t *)t10) + 752);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7m9fr84(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ttggq7ng4kp3p a1) {
    struct gm_fr_push_7m9fr84 F;
    void * gm_l0; /* l */
    gm_ttggq7ng4kp3p gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_atsvnjv();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_najgcks((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_ttggq7ng4kp3p t15 = gm_l1;
    GM_ST(gm_ttggq7ng4kp3p, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bpovr2k_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_bpovr2k_2 F;
    void * gm_l0; /* l */
    gm_tbbqefuhv2r8h gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_3v2gjd4_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h9tbucc_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_eb7kbhp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_eb7kbhp_2 F;
    void * gm_l0; /* l */
    gm_tlr9dp305htm7 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_lmbdkhb_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_4bta8ne_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4bta8ne_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_4bta8ne_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h9tbucc_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h9tbucc_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_najgcks(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_najgcks F;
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
    void * t3 = (void *)(((uint8_t *)t2) + 1616);
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)a1));
    gm_f_truncate_7r782uc(t3, t4);
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 1656);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)a1) + 8));
    gm_f_truncate_daelje0(t6, t7);
    void * t8 = gm_l0;
    void * t9 = (void *)(((uint8_t *)t8) + 1736);
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)a1) + 16));
    gm_f_truncate_dsb08pk(t9, t10);
    void * t11 = gm_l0;
    void * t12 = (void *)(((uint8_t *)t11) + 1696);
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)a1) + 24));
    gm_f_truncate_upeumbt(t12, t13);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_result_o9ras10(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_result_o9ras10 F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* err */
    gm_t88rcucg1b7uk gm_l2; /* ok */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_t88rcucg1b7uk t4 = gm_l2;
    gm_tgglga8ro3isc t5;
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t3);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 4), t4);
    gm_t53at80pfdus3 t6;
    memset(&t6, 0, sizeof t6);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)14ULL));
    GM_ST(gm_tgglga8ro3isc, ((uint8_t *)&t6 + 8), t5);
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
inline __attribute__((aligned(4))) uint8_t gm_f_revised_2tejg5u(void * a0, gm_cseahvg8v7p0vs a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_revised_2tejg5u F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    GM_STACK_CHECK_SHALLOW(&F, 59u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint32_t t6 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    uint8_t t7 = gm_f_is_revised_rat58ej(t5, t6);
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
inline __attribute__((aligned(4))) void * gm_f_unsupported_r3r7qdh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_unsupported_r3r7qdh F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 132u);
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
    gm_b0_1 t6 = gm_f_unsupported_t7lgvp9((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    gm_tl874t2atnlh3 t9 = gm_l1;
    void * t10 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unsupported_t7lgvp9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_unsupported_t7lgvp9 F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)gm_c3t36dlh4g5));
    gm_b16_8 t5 = gm_l2;
    gm_t6j6smj7qoctu t6;
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b16_8 t7 = gm_f_format_e79cvtl((void *)NULL, cx, NULL, &t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_b0_1 t9 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t2, t3, t8);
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
__attribute__((aligned(4))) void * gm_f_and_expr_4slhu5g(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_and_expr_4slhu5g F;
    void * gm_l0; /* cx */
    void * gm_l1; /* l */
    void * gm_l3; /* rhs */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    gm_t88rcucg1b7uk gm_l6; /* lt */
    gm_t88rcucg1b7uk gm_l7; /* present */
    gm_tkn42u7na3t81 gm_l8; /* err */
    gm_t88rcucg1b7uk gm_l9; /* t */
    gm_t88rcucg1b7uk gm_l10; /* e */
    gm_t88rcucg1b7uk gm_l11; /* ok */
    gm_t9805qtonbsag gm_l12; /* cap */
    gm_t08olq97rscn3 gm_l13; /* c */
    uint32_t gm_l14; /* id */
    void * gm_l15; /* r */
    gm_t88rcucg1b7uk gm_l16; /* rt */
    uint32_t gm_l17; /* id */
    void * gm_l18; /* inner */
    gm_t88rcucg1b7uk gm_l20; /* e */
    gm_t88rcucg1b7uk gm_l21; /* ty */
    void * gm_l22; /* value */
    gm_t88rcucg1b7uk gm_l23; /* f */
    uint32_t gm_l24; /* eid */
    void * gm_l25; /* failure */
    uint8_t gm_l26; /* plain */
    gm_t88rcucg1b7uk gm_l27; /* ty */
    void * gm_l28; /* value */
    void * gm_l29; /* absent */
    GM_STACK_CHECK(&F, 3869u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t53at80pfdus3 gm_l30;
    gm_t53at80pfdus3 gm_l31;
    uint8_t gm_l32;
    gm_t53at80pfdus3 gm_l33;
    uint8_t gm_l34;
    gm_t88rcucg1b7uk gm_l35;
    uint8_t gm_l36;
    gm_t53at80pfdus3 gm_l37;
    {
        void * t22 = gm_l0;
        void * t23 = GM_LD(void *, ((uint8_t *)t22));
        void * t24 = (void *)(((uint8_t *)t23) + 8);
        gm_l5 = t24;
        void * t25 = gm_l0;
        void * t26 = (void *)(((uint8_t *)t25) + 96);
        void * t27 = gm_l0;
        void * t28 = GM_LD(void *, ((uint8_t *)t27));
        void * t29 = gm_l1;
        gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t29));
        gm_t88rcucg1b7uk t31 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t26, t28, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t31;
        gm_t88rcucg1b7uk t32 = gm_l6;
        gm_l7 = t32;
        gm_tkn42u7na3t81 t33;
        memset(&t33, 0, sizeof t33);
        gm_l8 = t33;
        void * t34 = gm_l5;
        gm_t88rcucg1b7uk t35 = gm_l6;
        gm_f_kind_jcnt4hm((void *)&gm_l30, t34, GM_CONV(gm_csguankko4lmhd, t35));
        {
            {
                uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                uint8_t t37 = (uint8_t)(t36 == ((uint8_t)13ULL));
                if (!t37) {
                    goto gm_lb2;
                }
                gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l30) + 8));
                gm_l9 = t38;
                gm_t88rcucg1b7uk t39 = gm_l9;
                gm_l7 = t39;
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                uint8_t t41 = (uint8_t)(t40 == ((uint8_t)14ULL));
                if (!t41) {
                    goto gm_lb3;
                }
                gm_t88rcucg1b7uk t42 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l30) + 8));
                gm_l10 = t42;
                gm_t88rcucg1b7uk t43 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l30) + 8) + 4));
                gm_l11 = t43;
                gm_t88rcucg1b7uk t44 = gm_l11;
                gm_l7 = t44;
                gm_t88rcucg1b7uk t45 = gm_l10;
                gm_tkn42u7na3t81 t46;
                GM_ST(uint8_t, (uint8_t *)&t46 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t46 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t46), t45);
                ((uint8_t *)&t46)[4] = 1;
                gm_l8 = t46;
                goto gm_lb1;
            }
gm_lb3:;
            {
                void * t47 = gm_l0;
                void * t48 = GM_LD(void *, ((uint8_t *)t47));
                gm_tl874t2atnlh3 t49 = gm_l4;
                void * t50 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t48, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t50;
                goto gm_fret;
            }
gm_lb4:;
            gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 190, 5);
        }
gm_lb1:;
        void * t51 = gm_l0;
        gm_b0_1 t52 = gm_f_push_scope_mu7j3lg((void *)NULL, cx, NULL, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9805qtonbsag t53;
        memset(&t53, 0, sizeof t53);
        gm_l12 = t53;
        {
            {
                uint8_t t54 = (uint8_t)((((uint8_t *)&F.l2))[32] != 0);
                if (!t54) {
                    goto gm_lb6;
                }
                {
                    memmove(((uint8_t *)&gm_l13), ((uint8_t *)&F.l2), 32);
                }
                void * t55 = gm_l0;
                gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                gm_t88rcucg1b7uk t57 = gm_l7;
                gm_tl874t2atnlh3 t58 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l13) + 16));
                uint32_t t59 = gm_f_new_local_003h9es((void *)NULL, cx, NULL, t55, t56, t57, ((uint8_t)0), t58);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l14 = t59;
                void * t60 = gm_l0;
                void * t61 = GM_LD(void *, (((uint8_t *)t60) + 16));
                uint64_t t62 = GM_LD(uint64_t, ((((uint8_t *)t60) + 16) + 8));
                uint32_t t63 = gm_l14;
                if ((uintptr_t)t63 >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)t63, t62, gm_src2955num0q9tm, 202, 9);
                gm_t9qkh0rsooc8d t64;
                GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)2ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((((uint8_t *)t61) + (uintptr_t)t63 * 40) + 36), t64);
                {
                    void * t65 = gm_l0;
                    gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                    uint32_t t67 = gm_l14;
                    gm_tl874t2atnlh3 t68 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l13) + 16));
                    gm_ta6d02vm4prht t69;
                    memset(&t69, 0, sizeof t69);
                    GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)0ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t69 + 8), t67);
                    gm_b0_1 t70 = gm_f_declare_3l5mhoj((void *)NULL, cx, NULL, t65, t66, &t69, t68);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint32_t t71 = gm_l14;
                gm_t9805qtonbsag t72;
                GM_ST(uint8_t, (uint8_t *)&t72 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t72 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t72), t71);
                ((uint8_t *)&t72)[4] = 1;
                gm_l12 = t72;
                goto gm_lb5;
            }
gm_lb6:;
        }
gm_lb5:;
    }
    {
        void * t73 = gm_l0;
        void * t74 = gm_l3;
        gm_tkn42u7na3t81 t75;
        memset(&t75, 0, sizeof t75);
        void * t76 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t73, t74, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t76;
        void * t77 = gm_l0;
        gm_f_pop_scope_g5j7o4e(t77);
        void * t78 = gm_l0;
        void * t79 = (void *)(((uint8_t *)t78) + 96);
        void * t80 = gm_l0;
        void * t81 = GM_LD(void *, ((uint8_t *)t80));
        void * t82 = gm_l15;
        gm_t88rcucg1b7uk t83 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t82));
        gm_t88rcucg1b7uk t84 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t79, t81, t83);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l16 = t84;
        void * t85 = gm_l5;
        gm_t88rcucg1b7uk t86 = gm_l16;
        uint8_t t87 = gm_f_is_error_8k27gd1(t85, GM_CONV(gm_csguankko4lmhd, t86));
        if (t87) {
            void * t88 = gm_l0;
            void * t89 = GM_LD(void *, ((uint8_t *)t88));
            gm_tl874t2atnlh3 t90 = gm_l4;
            void * t91 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t89, t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t91;
            goto gm_fret;
        }
        void * t92 = gm_l5;
        gm_t88rcucg1b7uk t93 = gm_l16;
        gm_t53at80pfdus3 t94;
        gm_f_kind_jcnt4hm((void *)&t94, t92, GM_CONV(gm_csguankko4lmhd, t93));
        uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&t94) + 0));
        uint8_t t96 = (uint8_t)((t95 == ((uint8_t)4ULL)));
        gm_t53at80pfdus3 t97;
        memset(&t97, 0, sizeof t97);
        GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)4ULL));
        if (t96) {
            void * t98 = gm_l0;
            void * t99 = gm_l3;
            gm_tl874t2atnlh3 t100 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t99) + 80));
            void * t101 = gm_l0;
            gm_t88rcucg1b7uk t102 = gm_l16;
            gm_b16_8 t103 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t101, t102);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t104;
            GM_ST(gm_b16_8, ((uint8_t *)&t104 + 0), t103);
            gm_b16_8 t105 = gm_f_format_tbh8ctu((void *)NULL, cx, NULL, t104);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t106 = GM_LD(gm_b16_8, ((uint8_t *)&t105));
            gm_b0_1 t107 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t98, t100, t106);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t108 = gm_l0;
            void * t109 = GM_LD(void *, ((uint8_t *)t108));
            gm_tl874t2atnlh3 t110 = gm_l4;
            void * t111 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t109, t110);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t111;
            goto gm_fret;
        }
        {
            {
                uint8_t t112 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
                if (!t112) {
                    goto gm_lb8;
                }
                uint32_t t113 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
                gm_l17 = t113;
                gm_t88rcucg1b7uk t114 = gm_l7;
                uint32_t t115 = gm_l17;
                gm_tl874t2atnlh3 t116 = gm_l4;
                gm_tb38v5s9j1r32 t117;
                memset(&t117, 0, sizeof t117);
                GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)1ULL));
                GM_ST(uint32_t, ((uint8_t *)&t117 + 8), t115);
                void * t118 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t114, &t117, t116);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l18 = t118;
                goto gm_lb7;
            }
gm_lb8:;
            gm_t88rcucg1b7uk t119 = gm_l7;
            gm_tl874t2atnlh3 t120 = gm_l4;
            gm_tb38v5s9j1r32 t121;
            memset(&t121, 0, sizeof t121);
            GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)0ULL));
            void * t122 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t119, &t121, t120);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l18 = t122;
        }
gm_lb7:;
    }
    {
        gm_trqfvmjtt4sij t123;
        gm_f_list_58nr42v_2((void *)&t123, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l19 = t123;
        {
            {
                uint8_t t124 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
                if (!t124) {
                    goto gm_lb10;
                }
                gm_t88rcucg1b7uk t125 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l8));
                gm_l20 = t125;
                void * t126 = gm_l5;
                gm_t88rcucg1b7uk t127 = gm_l20;
                gm_t88rcucg1b7uk t128 = gm_l16;
                gm_t88rcucg1b7uk t129 = gm_f_result_o9ras10((void *)NULL, cx, NULL, t126, t127, t128);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l21 = t129;
                void * t130 = gm_l15;
                gm_l22 = t130;
                {
                    void * t131 = gm_l5;
                    gm_t88rcucg1b7uk t132 = gm_l16;
                    gm_f_kind_jcnt4hm((void *)&gm_l31, t131, GM_CONV(gm_csguankko4lmhd, t132));
                }
                {
                    {
                        uint8_t t133 = GM_LD(uint8_t, (((uint8_t *)&gm_l31) + 0));
                        uint8_t t134 = (uint8_t)(t133 == ((uint8_t)14ULL));
                        if (!t134) {
                            goto gm_lb12;
                        }
                        gm_t88rcucg1b7uk t135 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l31) + 8));
                        gm_l23 = t135;
                        gm_t88rcucg1b7uk t136 = gm_l23;
                        gm_t88rcucg1b7uk t137 = gm_l20;
                        uint8_t t138 = (!gm_eq9m6mvtmgde(((uint8_t *)&t136), ((uint8_t *)&t137)));
                        if (t138) {
                            void * t139 = gm_l0;
                            void * t140 = gm_l3;
                            gm_tl874t2atnlh3 t141 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t140) + 80));
                            void * t142 = gm_l0;
                            gm_t88rcucg1b7uk t143 = gm_l20;
                            gm_b16_8 t144 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t142, t143);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t145 = gm_l0;
                            gm_t88rcucg1b7uk t146 = gm_l23;
                            gm_b16_8 t147 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t145, t146);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t6j6smj7qoctu t148;
                            GM_ST(gm_b16_8, ((uint8_t *)&t148 + 0), t144);
                            GM_ST(gm_b16_8, ((uint8_t *)&t148 + 16), t147);
                            gm_b16_8 t149 = gm_f_format_2k0r6pc((void *)NULL, cx, NULL, &t148);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t150 = GM_LD(gm_b16_8, ((uint8_t *)&t149));
                            gm_b0_1 t151 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t139, t141, t150);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t152 = gm_l0;
                            void * t153 = GM_LD(void *, ((uint8_t *)t152));
                            gm_tl874t2atnlh3 t154 = gm_l4;
                            void * t155 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t153, t154);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t155;
                            goto gm_fret;
                        }
                        gm_t88rcucg1b7uk t156 = gm_l16;
                        gm_l21 = t156;
                        goto gm_lb11;
                    }
gm_lb12:;
                    {
                        uint8_t t157 = GM_LD(uint8_t, (((uint8_t *)&gm_l31) + 0));
                        uint8_t t158 = (uint8_t)(t157 == ((uint8_t)13ULL));
                        if (!t158) {
                            goto gm_lb13;
                        }
                        void * t159 = gm_l0;
                        void * t160 = gm_l3;
                        gm_tl874t2atnlh3 t161 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t160) + 80));
                        void * t162 = gm_l0;
                        gm_t88rcucg1b7uk t163 = gm_l16;
                        gm_b16_8 t164 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t162, t163);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t165;
                        GM_ST(gm_b16_8, ((uint8_t *)&t165 + 0), t164);
                        gm_b16_8 t166 = gm_f_format_rtpvufd((void *)NULL, cx, NULL, t165);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t167 = GM_LD(gm_b16_8, ((uint8_t *)&t166));
                        gm_b0_1 t168 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t159, t161, t167);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t169 = gm_l0;
                        void * t170 = GM_LD(void *, ((uint8_t *)t169));
                        gm_tl874t2atnlh3 t171 = gm_l4;
                        void * t172 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t170, t171);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t172;
                        goto gm_fret;
                    }
gm_lb13:;
                    {
                        void * t173 = gm_l0;
                        void * t174 = gm_l15;
                        gm_t88rcucg1b7uk t175 = gm_l21;
                        void * t176 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t173, t174, t175);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l22 = t176;
                        goto gm_lb11;
                    }
gm_lb14:;
                    gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 219, 9);
                }
gm_lb11:;
                void * t177 = gm_l0;
                gm_b16_8 t178;
                GM_ST(void *, (uint8_t *)&t178, (void *)(gm_smjdj58df6igl));
                GM_ST(uintptr_t, (uint8_t *)&t178 + 8, (uintptr_t)(7));
                gm_t88rcucg1b7uk t179 = gm_l20;
                gm_tl874t2atnlh3 t180 = gm_l4;
                uint32_t t181 = gm_f_new_local_003h9es((void *)NULL, cx, NULL, t177, t178, t179, ((uint8_t)0), t180);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l24 = t181;
                {
                    gm_t88rcucg1b7uk t182 = gm_l21;
                    gm_t88rcucg1b7uk t183 = gm_l20;
                    uint32_t t184 = gm_l24;
                    gm_tl874t2atnlh3 t185 = gm_l4;
                    gm_tmun1frmr8p8u t186;
                    memset(&t186, 0, sizeof t186);
                    GM_ST(uint8_t, ((uint8_t *)&t186 + 0), ((uint8_t)14ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t186 + 8), t184);
                    void * t187 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t183, &t186, t185);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tl874t2atnlh3 t188 = gm_l4;
                    gm_tmun1frmr8p8u t189;
                    memset(&t189, 0, sizeof t189);
                    GM_ST(uint8_t, ((uint8_t *)&t189 + 0), ((uint8_t)38ULL));
                    GM_ST(void *, ((uint8_t *)&t189 + 8), t187);
                    void * t190 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t182, &t189, t188);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l25 = t190;
                }
                {
                    void * t191 = (void *)((uint8_t *)&F.l19);
                    gm_t88rcucg1b7uk t192 = gm_l6;
                    void * t193 = gm_l18;
                    gm_tl874t2atnlh3 t194 = gm_l4;
                    gm_tb38v5s9j1r32 t195;
                    memset(&t195, 0, sizeof t195);
                    GM_ST(uint8_t, ((uint8_t *)&t195 + 0), ((uint8_t)6ULL));
                    GM_ST(void *, ((uint8_t *)&t195 + 8), t193);
                    void * t196 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t192, &t195, t194);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t197 = gm_l22;
                    gm_tbbqefuhv2r8h t198;
                    GM_ST(void *, ((uint8_t *)&t198 + 0), t196);
                    GM_ST(void *, ((uint8_t *)&t198 + 8), ((void *)0));
                    GM_ST(void *, ((uint8_t *)&t198 + 16), t197);
                    gm_b0_1 t199 = gm_f_push_bpovr2k_2((void *)NULL, cx, NULL, t191, &t198);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t200 = (void *)((uint8_t *)&F.l19);
                    gm_t88rcucg1b7uk t201 = gm_l6;
                    gm_t88rcucg1b7uk t202 = gm_l20;
                    uint32_t t203 = gm_l24;
                    gm_tl874t2atnlh3 t204 = gm_l4;
                    gm_tb38v5s9j1r32 t205;
                    memset(&t205, 0, sizeof t205);
                    GM_ST(uint8_t, ((uint8_t *)&t205 + 0), ((uint8_t)1ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t205 + 8), t203);
                    void * t206 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t202, &t205, t204);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tl874t2atnlh3 t207 = gm_l4;
                    gm_tb38v5s9j1r32 t208;
                    memset(&t208, 0, sizeof t208);
                    GM_ST(uint8_t, ((uint8_t *)&t208 + 0), ((uint8_t)7ULL));
                    GM_ST(void *, ((uint8_t *)&t208 + 8), t206);
                    void * t209 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t201, &t208, t207);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t210 = gm_l25;
                    gm_tbbqefuhv2r8h t211;
                    GM_ST(void *, ((uint8_t *)&t211 + 0), t209);
                    GM_ST(void *, ((uint8_t *)&t211 + 8), ((void *)0));
                    GM_ST(void *, ((uint8_t *)&t211 + 16), t210);
                    gm_b0_1 t212 = gm_f_push_bpovr2k_2((void *)NULL, cx, NULL, t200, &t211);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    gm_t88rcucg1b7uk t213 = gm_l21;
                    void * t214 = gm_l1;
                    gm_b16_8 t215 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
                    gm_tkaapcii86udk t216;
                    GM_ST(void *, ((uint8_t *)&t216 + 0), t214);
                    GM_ST(gm_b16_8, ((uint8_t *)&t216 + 8), t215);
                    gm_tl874t2atnlh3 t217 = gm_l4;
                    gm_tmun1frmr8p8u t218;
                    memset(&t218, 0, sizeof t218);
                    GM_ST(uint8_t, ((uint8_t *)&t218 + 0), ((uint8_t)43ULL));
                    GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t218 + 8), t216);
                    void * t219 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t213, &t218, t217);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t219;
                    goto gm_fret;
                }
            }
gm_lb10:;
        }
gm_lb9:;
    }
    {
        void * t220 = gm_l5;
        gm_t88rcucg1b7uk t221 = gm_l16;
        gm_f_kind_jcnt4hm((void *)&gm_l33, t220, GM_CONV(gm_csguankko4lmhd, t221));
        {
            {
                uint8_t t222 = GM_LD(uint8_t, (((uint8_t *)&gm_l33) + 0));
                uint8_t t223 = (uint8_t)(t222 == ((uint8_t)14ULL));
                if (!t223) {
                    goto gm_lb16;
                }
                gm_l32 = ((uint8_t)1);
                goto gm_lb15;
            }
gm_lb16:;
            {
                gm_l32 = ((uint8_t)0);
                goto gm_lb15;
            }
gm_lb17:;
            gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 239, 8);
        }
gm_lb15:;
        uint8_t t224 = gm_l32;
        if (t224) {
            void * t225 = gm_l0;
            void * t226 = gm_l3;
            gm_tl874t2atnlh3 t227 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t226) + 80));
            void * t228 = gm_l0;
            gm_t88rcucg1b7uk t229 = gm_l16;
            gm_b16_8 t230 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t228, t229);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t231;
            GM_ST(gm_b16_8, ((uint8_t *)&t231 + 0), t230);
            gm_b16_8 t232 = gm_f_format_1q0n8v4((void *)NULL, cx, NULL, t231);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t233 = GM_LD(gm_b16_8, ((uint8_t *)&t232));
            gm_b0_1 t234 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t225, t227, t233);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t235 = gm_l0;
            void * t236 = GM_LD(void *, ((uint8_t *)t235));
            gm_tl874t2atnlh3 t237 = gm_l4;
            void * t238 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t236, t237);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t238;
            goto gm_fret;
        }
        void * t239 = gm_l5;
        gm_t88rcucg1b7uk t240 = gm_l16;
        uint8_t t241 = gm_f_is_unit_n83ttnb(t239, GM_CONV(gm_csguankko4lmhd, t240));
        if (t241) {
            gm_l34 = ((uint8_t)1);
        } else {
            void * t242 = gm_l5;
            gm_t88rcucg1b7uk t243 = gm_l16;
            gm_t53at80pfdus3 t244;
            gm_f_kind_jcnt4hm((void *)&t244, t242, GM_CONV(gm_csguankko4lmhd, t243));
            uint8_t t245 = GM_LD(uint8_t, (((uint8_t *)&t244) + 0));
            uint8_t t246 = (uint8_t)((t245 == ((uint8_t)5ULL)));
            gm_t53at80pfdus3 t247;
            memset(&t247, 0, sizeof t247);
            GM_ST(uint8_t, ((uint8_t *)&t247 + 0), ((uint8_t)5ULL));
            gm_l34 = t246;
        }
        uint8_t t248 = gm_l34;
        gm_l26 = t248;
        uint8_t t249 = gm_l26;
        if (t249) {
            void * t250 = gm_l5;
            gm_t88rcucg1b7uk t251 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t250);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l27 = t251;
        } else {
            void * t252 = gm_l5;
            gm_t88rcucg1b7uk t253 = gm_l16;
            gm_f_kind_jcnt4hm((void *)&gm_l37, t252, GM_CONV(gm_csguankko4lmhd, t253));
            {
                {
                    uint8_t t254 = GM_LD(uint8_t, (((uint8_t *)&gm_l37) + 0));
                    uint8_t t255 = (uint8_t)(t254 == ((uint8_t)13ULL));
                    if (!t255) {
                        goto gm_lb19;
                    }
                    gm_l36 = ((uint8_t)1);
                    goto gm_lb18;
                }
gm_lb19:;
                {
                    gm_l36 = ((uint8_t)0);
                    goto gm_lb18;
                }
gm_lb20:;
                gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 244, 43);
            }
gm_lb18:;
            uint8_t t256 = gm_l36;
            if (t256) {
                gm_t88rcucg1b7uk t257 = gm_l16;
                gm_l35 = t257;
            } else {
                void * t258 = gm_l5;
                gm_t88rcucg1b7uk t259 = gm_l16;
                gm_t88rcucg1b7uk t260 = gm_f_optional_rh6okj3((void *)NULL, cx, NULL, t258, t259);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l35 = t260;
            }
            gm_t88rcucg1b7uk t261 = gm_l35;
            gm_l27 = t261;
        }
    }
    {
        uint8_t t262 = gm_l26;
        if (t262) {
            void * t263 = gm_l15;
            gm_l28 = t263;
        } else {
            void * t264 = gm_l0;
            void * t265 = gm_l15;
            gm_t88rcucg1b7uk t266 = gm_l27;
            void * t267 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t264, t265, t266);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l28 = t267;
        }
        uint8_t t268 = gm_l26;
        if (t268) {
            void * t269 = gm_l0;
            void * t270 = GM_LD(void *, ((uint8_t *)t269));
            gm_tl874t2atnlh3 t271 = gm_l4;
            void * t272 = gm_f_unit_ohk62mc((void *)NULL, cx, NULL, t270, t271);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l29 = t272;
        } else {
            gm_t88rcucg1b7uk t273 = gm_l27;
            gm_tl874t2atnlh3 t274 = gm_l4;
            gm_tmun1frmr8p8u t275;
            memset(&t275, 0, sizeof t275);
            GM_ST(uint8_t, ((uint8_t *)&t275 + 0), ((uint8_t)6ULL));
            void * t276 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t273, &t275, t274);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l29 = t276;
        }
        void * t277 = (void *)((uint8_t *)&F.l19);
        gm_t88rcucg1b7uk t278 = gm_l6;
        void * t279 = gm_l18;
        gm_tl874t2atnlh3 t280 = gm_l4;
        gm_tb38v5s9j1r32 t281;
        memset(&t281, 0, sizeof t281);
        GM_ST(uint8_t, ((uint8_t *)&t281 + 0), ((uint8_t)5ULL));
        GM_ST(void *, ((uint8_t *)&t281 + 8), t279);
        void * t282 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t278, &t281, t280);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t283 = gm_l28;
        gm_tbbqefuhv2r8h t284;
        GM_ST(void *, ((uint8_t *)&t284 + 0), t282);
        GM_ST(void *, ((uint8_t *)&t284 + 8), ((void *)0));
        GM_ST(void *, ((uint8_t *)&t284 + 16), t283);
        gm_b0_1 t285 = gm_f_push_bpovr2k_2((void *)NULL, cx, NULL, t277, &t284);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t286 = (void *)((uint8_t *)&F.l19);
        gm_t88rcucg1b7uk t287 = gm_l6;
        gm_tl874t2atnlh3 t288 = gm_l4;
        gm_tb38v5s9j1r32 t289;
        memset(&t289, 0, sizeof t289);
        GM_ST(uint8_t, ((uint8_t *)&t289 + 0), ((uint8_t)4ULL));
        void * t290 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t287, &t289, t288);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t291 = gm_l29;
        gm_tbbqefuhv2r8h t292;
        GM_ST(void *, ((uint8_t *)&t292 + 0), t290);
        GM_ST(void *, ((uint8_t *)&t292 + 8), ((void *)0));
        GM_ST(void *, ((uint8_t *)&t292 + 16), t291);
        gm_b0_1 t293 = gm_f_push_bpovr2k_2((void *)NULL, cx, NULL, t286, &t292);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t294 = gm_l27;
        void * t295 = gm_l1;
        gm_b16_8 t296 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
        gm_tkaapcii86udk t297;
        GM_ST(void *, ((uint8_t *)&t297 + 0), t295);
        GM_ST(gm_b16_8, ((uint8_t *)&t297 + 8), t296);
        gm_tl874t2atnlh3 t298 = gm_l4;
        gm_tmun1frmr8p8u t299;
        memset(&t299, 0, sizeof t299);
        GM_ST(uint8_t, ((uint8_t *)&t299 + 0), ((uint8_t)43ULL));
        GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t299 + 8), t297);
        void * t300 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t294, &t299, t298);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t300;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_else_after_error_349u6it(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2) {
    struct gm_fr_else_after_error_349u6it F;
    void * gm_l0; /* cx */
    void * gm_l2; /* rhs */
    gm_t08olq97rscn3 gm_l3; /* c */
    uint32_t gm_l4; /* id */
    GM_STACK_CHECK(&F, 321u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    void * t4 = gm_l0;
    gm_b0_1 t5 = gm_f_push_scope_mu7j3lg((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t6 = (uint8_t)((((uint8_t *)a1))[32] != 0);
            if (!t6) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l3), ((uint8_t *)a1), 32);
            }
            void * t7 = gm_l0;
            gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
            void * t9 = gm_l0;
            void * t10 = GM_LD(void *, ((uint8_t *)t9));
            void * t11 = (void *)(((uint8_t *)t10) + 8);
            gm_t88rcucg1b7uk t12 = gm_f_error_ki8i3k6((void *)NULL, cx, NULL, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tl874t2atnlh3 t13 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l3) + 16));
            uint32_t t14 = gm_f_new_local_003h9es((void *)NULL, cx, NULL, t7, t8, t12, ((uint8_t)0), t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l4 = t14;
            {
                void * t15 = gm_l0;
                gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                uint32_t t17 = gm_l4;
                gm_tl874t2atnlh3 t18 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l3) + 16));
                gm_ta6d02vm4prht t19;
                memset(&t19, 0, sizeof t19);
                GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t19 + 8), t17);
                gm_b0_1 t20 = gm_f_declare_3l5mhoj((void *)NULL, cx, NULL, t15, t16, &t19, t18);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t21 = gm_l0;
    void * t22 = gm_l2;
    gm_tkn42u7na3t81 t23;
    memset(&t23, 0, sizeof t23);
    void * t24 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t21, t22, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t25 = gm_l0;
    gm_f_pop_scope_g5j7o4e(t25);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_else_checked_gc4bp0b(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, const void * a3, void * a4, gm_tkn42u7na3t81 a5, gm_tl874t2atnlh3 a6) {
    struct gm_fr_else_checked_gc4bp0b F;
    void * gm_l0; /* cx */
    void * gm_l1; /* l0 */
    void * gm_l2; /* lhs */
    void * gm_l4; /* rhs */
    gm_tkn42u7na3t81 gm_l5; /* expect */
    gm_tl874t2atnlh3 gm_l6; /* span */
    void * gm_l7; /* tys */
    void * gm_l8; /* l */
    gm_b16_8 gm_l9; /* word */
    gm_t88rcucg1b7uk gm_l10; /* lt */
    gm_t88rcucg1b7uk gm_l11; /* present */
    gm_tkn42u7na3t81 gm_l12; /* err */
    gm_t88rcucg1b7uk gm_l13; /* t */
    gm_t88rcucg1b7uk gm_l14; /* e */
    gm_t88rcucg1b7uk gm_l15; /* ok */
    gm_t88rcucg1b7uk gm_l17; /* t */
    gm_t9805qtonbsag gm_l18; /* cap */
    gm_t08olq97rscn3 gm_l19; /* c */
    gm_t88rcucg1b7uk gm_l20; /* e */
    uint32_t gm_l21; /* id */
    gm_tkn42u7na3t81 gm_l22; /* rhs_expect */
    gm_t9qkh0rsooc8d gm_l23; /* op */
    gm_t88rcucg1b7uk gm_l24; /* t */
    gm_t88rcucg1b7uk gm_l25; /* e */
    void * gm_l26; /* r */
    gm_t88rcucg1b7uk gm_l27; /* rt */
    uint8_t gm_l28; /* rewraps */
    gm_t88rcucg1b7uk gm_l29; /* ok */
    gm_t88rcucg1b7uk gm_l30; /* ty */
    gm_t88rcucg1b7uk gm_l31; /* lifted */
    GM_STACK_CHECK(&F, 2360u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    memcpy(&F.l3, a3, sizeof F.l3);
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_t53at80pfdus3 gm_l32;
    gm_t88rcucg1b7uk gm_l33;
    uint8_t gm_l34;
    gm_t53at80pfdus3 gm_l35;
    gm_t53at80pfdus3 gm_l36;
    uint8_t gm_l37;
    uint8_t gm_l38;
    uint8_t gm_l39;
    gm_t53at80pfdus3 gm_l40;
    uint8_t gm_l41;
    gm_tkn42u7na3t81 gm_l42;
    {
        void * t39 = gm_l0;
        void * t40 = GM_LD(void *, ((uint8_t *)t39));
        void * t41 = (void *)(((uint8_t *)t40) + 8);
        gm_l7 = t41;
        void * t42 = gm_l1;
        gm_l8 = t42;
        void * t43 = gm_l0;
        gm_tl874t2atnlh3 t44 = gm_l6;
        uint8_t t45 = gm_f_revised_2tejg5u(t43, GM_CONV(gm_cseahvg8v7p0vs, t44));
        if (t45) {
            gm_b16_8 t46;
            GM_ST(void *, (uint8_t *)&t46, (void *)(gm_spi47lg4tr80j));
            GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(2));
            gm_l9 = t46;
        } else {
            gm_b16_8 t47;
            GM_ST(void *, (uint8_t *)&t47, (void *)(gm_s9es2tos1bhfp));
            GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(4));
            gm_l9 = t47;
        }
        void * t48 = gm_l0;
        void * t49 = (void *)(((uint8_t *)t48) + 96);
        void * t50 = gm_l0;
        void * t51 = GM_LD(void *, ((uint8_t *)t50));
        void * t52 = gm_l8;
        gm_t88rcucg1b7uk t53 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t52));
        gm_t88rcucg1b7uk t54 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t49, t51, t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t54;
        gm_t88rcucg1b7uk t55 = gm_l10;
        gm_l11 = t55;
        gm_tkn42u7na3t81 t56;
        memset(&t56, 0, sizeof t56);
        gm_l12 = t56;
        void * t57 = gm_l7;
        gm_t88rcucg1b7uk t58 = gm_l10;
        gm_f_kind_jcnt4hm((void *)&gm_l32, t57, GM_CONV(gm_csguankko4lmhd, t58));
        {
            {
                uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&gm_l32) + 0));
                uint8_t t60 = (uint8_t)(t59 == ((uint8_t)13ULL));
                if (!t60) {
                    goto gm_lb2;
                }
                gm_t88rcucg1b7uk t61 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l32) + 8));
                gm_l13 = t61;
                gm_t88rcucg1b7uk t62 = gm_l13;
                gm_l11 = t62;
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&gm_l32) + 0));
                uint8_t t64 = (uint8_t)(t63 == ((uint8_t)14ULL));
                if (!t64) {
                    goto gm_lb3;
                }
                gm_t88rcucg1b7uk t65 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l32) + 8));
                gm_l14 = t65;
                gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l32) + 8) + 4));
                gm_l15 = t66;
                gm_t88rcucg1b7uk t67 = gm_l15;
                gm_l11 = t67;
                gm_t88rcucg1b7uk t68 = gm_l14;
                gm_tkn42u7na3t81 t69;
                GM_ST(uint8_t, (uint8_t *)&t69 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t69 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t69), t68);
                ((uint8_t *)&t69)[4] = 1;
                gm_l12 = t69;
                goto gm_lb1;
            }
gm_lb3:;
            {
                uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l32) + 0));
                uint8_t t71 = (uint8_t)(t70 == ((uint8_t)26ULL));
                if (!t71) {
                    goto gm_lb4;
                }
                void * t72 = gm_l0;
                void * t73 = gm_l4;
                gm_b0_1 t74 = gm_f_else_after_error_349u6it((void *)NULL, cx, NULL, t72, &(*(gm_t1s75i08qtptd *)((uint8_t *)&F.l3)), t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t75 = gm_l0;
                void * t76 = GM_LD(void *, ((uint8_t *)t75));
                gm_tl874t2atnlh3 t77 = gm_l6;
                void * t78 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t76, t77);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t78;
                goto gm_fret;
            }
gm_lb4:;
            {
                void * t79 = gm_l7;
                gm_t88rcucg1b7uk t80 = gm_l10;
                uint8_t t81 = gm_f_mentions_error_37knu7r(t79, GM_CONV(gm_csguankko4lmhd, t80));
                uint8_t t82 = (uint8_t)!t81;
                if (t82) {
                    {
                        void * t83 = gm_l2;
                        gm_tl874t2atnlh3 t84 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t83) + 80));
                        gm_b16_8 t85 = gm_l9;
                        void * t86 = gm_l0;
                        gm_t88rcucg1b7uk t87 = gm_l10;
                        gm_b16_8 t88 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t86, t87);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6j6smj7qoctu t89;
                        GM_ST(gm_b16_8, ((uint8_t *)&t89 + 0), t85);
                        GM_ST(gm_b16_8, ((uint8_t *)&t89 + 16), t88);
                        gm_b16_8 t90 = gm_f_format_92pkafs((void *)NULL, cx, NULL, &t89);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&t90));
                        gm_t4gut2c9fj1kt t92;
                        gm_f_error_s6hn871((void *)&t92, (void *)NULL, cx, NULL, t84, t91);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l16 = t92;
                    }
                    void * t93 = (void *)((uint8_t *)&F.l16);
                    gm_b16_8 t94 = gm_l9;
                    gm_tnpifv20irnph t95;
                    GM_ST(gm_b16_8, ((uint8_t *)&t95 + 0), t94);
                    gm_b16_8 t96 = gm_f_format_1sb7r5j((void *)NULL, cx, NULL, t95);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)&t96));
                    uint32_t t98 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
                    void * t99 = gm_l2;
                    uint32_t t100 = GM_LD(uint32_t, ((((uint8_t *)t99) + 80) + 8));
                    uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 8));
                    gm_tl874t2atnlh3 t102;
                    GM_ST(uint32_t, ((uint8_t *)&t102 + 0), t98);
                    GM_ST(uint32_t, ((uint8_t *)&t102 + 4), t100);
                    GM_ST(uint32_t, ((uint8_t *)&t102 + 8), t101);
                    gm_b16_8 t103;
                    GM_ST(void *, (uint8_t *)&t103, (void *)(gm_sr4qbrk6tlgaa));
                    GM_ST(uintptr_t, (uint8_t *)&t103 + 8, (uintptr_t)(0));
                    gm_b0_1 t104 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t93, t97, t102, t103);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t105 = gm_l0;
                        void * t106 = GM_LD(void *, ((uint8_t *)t105));
                        gm_b0_1 t107 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t106, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l16)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t108 = gm_l0;
                        void * t109 = gm_l4;
                        gm_b0_1 t110 = gm_f_else_after_error_349u6it((void *)NULL, cx, NULL, t108, &(*(gm_t1s75i08qtptd *)((uint8_t *)&F.l3)), t109);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t111 = (uint8_t)((((uint8_t *)&gm_l5))[4] != 0);
                            if (!t111) {
                                goto gm_lb7;
                            }
                            gm_t88rcucg1b7uk t112 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l5));
                            gm_l17 = t112;
                            void * t113 = gm_l0;
                            void * t114 = (void *)(((uint8_t *)t113) + 96);
                            void * t115 = gm_l0;
                            void * t116 = GM_LD(void *, ((uint8_t *)t115));
                            gm_t88rcucg1b7uk t117 = gm_l17;
                            gm_t88rcucg1b7uk t118 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t114, t116, t117);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l33 = t118;
                            uint32_t t119 = GM_LD(uint32_t, ((uint8_t *)&gm_l33));
                            uint32_t t120 = GM_LD(uint32_t, ((uint8_t *)&gm_l10));
                            uint8_t t121 = (!(t119 == t120));
                            if (!t121) {
                                goto gm_lb7;
                            }
                            void * t122 = gm_l0;
                            void * t123 = GM_LD(void *, ((uint8_t *)t122));
                            gm_tl874t2atnlh3 t124 = gm_l6;
                            void * t125 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t123, t124);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t125;
                            goto gm_fret;
                        }
gm_lb7:;
                    }
gm_lb6:;
                    void * t126 = gm_l8;
                    F.ret = t126;
                    goto gm_fret;
                }
                void * t127 = gm_l0;
                void * t128 = gm_l4;
                gm_b0_1 t129 = gm_f_else_after_error_349u6it((void *)NULL, cx, NULL, t127, &(*(gm_t1s75i08qtptd *)((uint8_t *)&F.l3)), t128);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t130 = gm_l0;
                void * t131 = GM_LD(void *, ((uint8_t *)t130));
                gm_tl874t2atnlh3 t132 = gm_l6;
                void * t133 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t131, t132);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t133;
                goto gm_fret;
            }
gm_lb5:;
            gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 109, 5);
        }
gm_lb1:;
    }
    {
        void * t134 = gm_l0;
        gm_b0_1 t135 = gm_f_push_scope_mu7j3lg((void *)NULL, cx, NULL, t134);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9805qtonbsag t136;
        memset(&t136, 0, sizeof t136);
        gm_l18 = t136;
        {
            {
                uint8_t t137 = (uint8_t)((((uint8_t *)&F.l3))[32] != 0);
                if (!t137) {
                    goto gm_lb9;
                }
                memmove(((uint8_t *)&gm_l19), ((uint8_t *)&F.l3), 32);
                {
                    {
                        uint8_t t138 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
                        if (!t138) {
                            goto gm_lb11;
                        }
                        gm_t88rcucg1b7uk t139 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l12));
                        gm_l20 = t139;
                        void * t140 = gm_l0;
                        gm_b16_8 t141 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l19));
                        gm_t88rcucg1b7uk t142 = gm_l20;
                        gm_tl874t2atnlh3 t143 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l19) + 16));
                        uint32_t t144 = gm_f_new_local_003h9es((void *)NULL, cx, NULL, t140, t141, t142, ((uint8_t)0), t143);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l21 = t144;
                        void * t145 = gm_l0;
                        void * t146 = GM_LD(void *, (((uint8_t *)t145) + 16));
                        uint64_t t147 = GM_LD(uint64_t, ((((uint8_t *)t145) + 16) + 8));
                        uint32_t t148 = gm_l21;
                        if ((uintptr_t)t148 >= (uintptr_t)(t147)) gm_trap_index((uintptr_t)t148, t147, gm_src2955num0q9tm, 139, 13);
                        gm_t9qkh0rsooc8d t149;
                        GM_ST(uint8_t, ((uint8_t *)&t149 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_t9qkh0rsooc8d, ((((uint8_t *)t146) + (uintptr_t)t148 * 40) + 36), t149);
                        void * t150 = gm_l0;
                        gm_b16_8 t151 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l19));
                        uint32_t t152 = gm_l21;
                        gm_tl874t2atnlh3 t153 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l19) + 16));
                        gm_ta6d02vm4prht t154;
                        memset(&t154, 0, sizeof t154);
                        GM_ST(uint8_t, ((uint8_t *)&t154 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t154 + 8), t152);
                        gm_b0_1 t155 = gm_f_declare_3l5mhoj((void *)NULL, cx, NULL, t150, t151, &t154, t153);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t156 = gm_l21;
                        gm_t9805qtonbsag t157;
                        GM_ST(uint8_t, (uint8_t *)&t157 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t157 + 6, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t157), t156);
                        ((uint8_t *)&t157)[4] = 1;
                        gm_l18 = t157;
                        goto gm_lb10;
                    }
gm_lb11:;
                    void * t158 = gm_l0;
                    gm_tl874t2atnlh3 t159 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l19) + 16));
                    gm_b16_8 t160 = gm_l9;
                    gm_tnpifv20irnph t161;
                    GM_ST(gm_b16_8, ((uint8_t *)&t161 + 0), t160);
                    gm_b16_8 t162 = gm_f_format_uko5ljl((void *)NULL, cx, NULL, t161);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t163 = GM_LD(gm_b16_8, ((uint8_t *)&t162));
                    gm_b0_1 t164 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t158, t159, t163);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
gm_lb10:;
                goto gm_lb8;
            }
gm_lb9:;
        }
gm_lb8:;
        gm_t88rcucg1b7uk t165 = gm_l11;
        gm_tkn42u7na3t81 t166;
        GM_ST(uint8_t, (uint8_t *)&t166 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t166 + 6, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t166), t165);
        ((uint8_t *)&t166)[4] = 1;
        gm_l22 = t166;
        {
            {
                void * t167 = gm_l4;
                uint8_t t168 = GM_LD(uint8_t, ((((uint8_t *)t167) + 8) + 0));
                uint8_t t169 = (uint8_t)(t168 == ((uint8_t)12ULL));
                if (!t169) {
                    goto gm_lb13;
                }
                gm_t9qkh0rsooc8d t170 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t167) + 8) + 8));
                gm_l23 = t170;
                gm_t9qkh0rsooc8d t171 = gm_l23;
                uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)&t171) + 0));
                uint8_t t173 = (uint8_t)((t172 == ((uint8_t)3ULL)));
                if (!t173) {
                    goto gm_lb13;
                }
                gm_tkn42u7na3t81 t174;
                memset(&t174, 0, sizeof t174);
                gm_t9qkh0rsooc8d t175;
                GM_ST(uint8_t, ((uint8_t *)&t175 + 0), ((uint8_t)3ULL));
                gm_l22 = t174;
                {
                    {
                        uint8_t t176 = (uint8_t)((((uint8_t *)&gm_l5))[4] != 0);
                        if (!t176) {
                            goto gm_lb15;
                        }
                        gm_t88rcucg1b7uk t177 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l5));
                        gm_l24 = t177;
                        void * t178 = gm_l7;
                        gm_t88rcucg1b7uk t179 = gm_l24;
                        gm_f_kind_jcnt4hm((void *)&gm_l35, t178, GM_CONV(gm_csguankko4lmhd, t179));
                        {
                            {
                                uint8_t t180 = GM_LD(uint8_t, (((uint8_t *)&gm_l35) + 0));
                                uint8_t t181 = (uint8_t)(t180 == ((uint8_t)14ULL));
                                if (!t181) {
                                    goto gm_lb17;
                                }
                                gm_l34 = ((uint8_t)1);
                                goto gm_lb16;
                            }
gm_lb17:;
                            {
                                gm_l34 = ((uint8_t)0);
                                goto gm_lb16;
                            }
gm_lb18:;
                            gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 150, 29);
                        }
gm_lb16:;
                        uint8_t t182 = gm_l34;
                        if (!t182) {
                            goto gm_lb15;
                        }
                        gm_t88rcucg1b7uk t183 = gm_l24;
                        gm_tkn42u7na3t81 t184;
                        GM_ST(uint8_t, (uint8_t *)&t184 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t184 + 6, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t184), t183);
                        ((uint8_t *)&t184)[4] = 1;
                        gm_l22 = t184;
                        goto gm_lb14;
                    }
gm_lb15:;
                    {
                        {
                            void * t185 = gm_l7;
                            void * t186 = gm_l0;
                            gm_t88rcucg1b7uk t187 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t186) + 152));
                            gm_f_kind_jcnt4hm((void *)&gm_l36, t185, GM_CONV(gm_csguankko4lmhd, t187));
                            uint8_t t188 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                            uint8_t t189 = (uint8_t)(t188 == ((uint8_t)14ULL));
                            if (!t189) {
                                goto gm_lb20;
                            }
                            gm_t88rcucg1b7uk t190 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l36) + 8));
                            gm_l25 = t190;
                            void * t191 = gm_l7;
                            gm_t88rcucg1b7uk t192 = gm_l25;
                            gm_t88rcucg1b7uk t193 = gm_l11;
                            gm_t88rcucg1b7uk t194 = gm_f_result_o9ras10((void *)NULL, cx, NULL, t191, t192, t193);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tkn42u7na3t81 t195;
                            GM_ST(uint8_t, (uint8_t *)&t195 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t195 + 6, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t195), t194);
                            ((uint8_t *)&t195)[4] = 1;
                            gm_l22 = t195;
                            goto gm_lb19;
                        }
gm_lb20:;
                    }
gm_lb19:;
                }
gm_lb14:;
                goto gm_lb12;
            }
gm_lb13:;
            {
                {
                    {
                        void * t196 = gm_l4;
                        uint8_t t197 = GM_LD(uint8_t, ((((uint8_t *)t196) + 8) + 0));
                        uint8_t t198 = (uint8_t)((t197 == ((uint8_t)4ULL)));
                        if (!t198) {
                            goto gm_lb22;
                        }
                    }
                    {
                        {
                            uint8_t t199 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
                            if (t199) {
                                goto gm_lb24;
                            }
                            gm_l37 = ((uint8_t)0);
                            goto gm_lb23;
                        }
gm_lb24:;
                        {
                            gm_l37 = ((uint8_t)1);
                            goto gm_lb23;
                        }
gm_lb25:;
                        gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 155, 37);
                    }
gm_lb23:;
                    uint8_t t200 = gm_l37;
                    if (!t200) {
                        goto gm_lb22;
                    }
                    void * t201 = gm_l7;
                    gm_t88rcucg1b7uk t202 = gm_l11;
                    gm_t88rcucg1b7uk t203 = gm_f_optional_rh6okj3((void *)NULL, cx, NULL, t201, t202);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tkn42u7na3t81 t204;
                    GM_ST(uint8_t, (uint8_t *)&t204 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t204 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t204), t203);
                    ((uint8_t *)&t204)[4] = 1;
                    gm_l22 = t204;
                    goto gm_lb21;
                }
gm_lb22:;
            }
gm_lb21:;
        }
gm_lb12:;
    }
    {
        void * t205 = gm_l0;
        void * t206 = gm_l4;
        gm_tkn42u7na3t81 t207 = gm_l22;
        void * t208 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t205, t206, t207);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l26 = t208;
        void * t209 = gm_l0;
        gm_f_pop_scope_g5j7o4e(t209);
        void * t210 = gm_l0;
        void * t211 = (void *)(((uint8_t *)t210) + 96);
        void * t212 = gm_l0;
        void * t213 = GM_LD(void *, ((uint8_t *)t212));
        void * t214 = gm_l26;
        gm_t88rcucg1b7uk t215 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t214));
        gm_t88rcucg1b7uk t216 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t211, t213, t215);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l27 = t216;
        {
            {
                uint8_t t217 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
                if (t217) {
                    goto gm_lb27;
                }
                gm_l39 = ((uint8_t)0);
                goto gm_lb26;
            }
gm_lb27:;
            {
                gm_l39 = ((uint8_t)1);
                goto gm_lb26;
            }
gm_lb28:;
            gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 163, 16);
        }
gm_lb26:;
        uint8_t t218 = gm_l39;
        if (t218) {
            gm_t88rcucg1b7uk t219 = gm_l27;
            void * t220 = gm_l7;
            gm_t88rcucg1b7uk t221 = gm_l11;
            gm_t88rcucg1b7uk t222 = gm_f_optional_rh6okj3((void *)NULL, cx, NULL, t220, t221);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t223 = (gm_eq9m6mvtmgde(((uint8_t *)&t219), ((uint8_t *)&t222)));
            gm_l38 = t223;
        } else {
            gm_l38 = ((uint8_t)0);
        }
        uint8_t t224 = gm_l38;
        gm_l28 = t224;
        {
            {
                void * t225 = gm_l7;
                gm_t88rcucg1b7uk t226 = gm_l27;
                gm_f_kind_jcnt4hm((void *)&gm_l40, t225, GM_CONV(gm_csguankko4lmhd, t226));
                uint8_t t227 = GM_LD(uint8_t, (((uint8_t *)&gm_l40) + 0));
                uint8_t t228 = (uint8_t)(t227 == ((uint8_t)14ULL));
                if (!t228) {
                    goto gm_lb30;
                }
                gm_t88rcucg1b7uk t229 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l40) + 8) + 4));
                gm_l29 = t229;
                gm_t88rcucg1b7uk t230 = gm_l29;
                gm_t88rcucg1b7uk t231 = gm_l11;
                uint8_t t232 = (gm_eq9m6mvtmgde(((uint8_t *)&t230), ((uint8_t *)&t231)));
                if (!t232) {
                    goto gm_lb30;
                }
                gm_l28 = ((uint8_t)1);
                goto gm_lb29;
            }
gm_lb30:;
        }
gm_lb29:;
        gm_t88rcucg1b7uk t233 = gm_l11;
        gm_l30 = t233;
        void * t234 = gm_l7;
        gm_t88rcucg1b7uk t235 = gm_l27;
        gm_t53at80pfdus3 t236;
        gm_f_kind_jcnt4hm((void *)&t236, t234, GM_CONV(gm_csguankko4lmhd, t235));
        uint8_t t237 = GM_LD(uint8_t, (((uint8_t *)&t236) + 0));
        uint8_t t238 = (uint8_t)((t237 == ((uint8_t)5ULL)));
        gm_t53at80pfdus3 t239;
        memset(&t239, 0, sizeof t239);
        GM_ST(uint8_t, ((uint8_t *)&t239 + 0), ((uint8_t)5ULL));
        if (t238) {
            gm_t88rcucg1b7uk t240 = gm_l11;
            gm_l30 = t240;
        } else {
            {
                {
                    gm_t88rcucg1b7uk t241 = gm_l27;
                    gm_t88rcucg1b7uk t242 = gm_l10;
                    uint8_t t243 = (gm_eq9m6mvtmgde(((uint8_t *)&t241), ((uint8_t *)&t242)));
                    if (!t243) {
                        goto gm_lb32;
                    }
                    {
                        {
                            uint8_t t244 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
                            if (t244) {
                                goto gm_lb34;
                            }
                            gm_l41 = ((uint8_t)1);
                            goto gm_lb33;
                        }
gm_lb34:;
                        {
                            gm_l41 = ((uint8_t)0);
                            goto gm_lb33;
                        }
gm_lb35:;
                        gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 168, 28);
                    }
gm_lb33:;
                    uint8_t t245 = gm_l41;
                    if (!t245) {
                        goto gm_lb32;
                    }
                    gm_t88rcucg1b7uk t246 = gm_l10;
                    gm_l30 = t246;
                    goto gm_lb31;
                }
gm_lb32:;
                uint8_t t247 = gm_l28;
                if (t247) {
                    gm_t88rcucg1b7uk t248 = gm_l27;
                    gm_l30 = t248;
                } else {
                    {
                        {
                            void * t249 = gm_l0;
                            gm_t88rcucg1b7uk t250 = gm_l10;
                            gm_t88rcucg1b7uk t251 = gm_l11;
                            gm_t88rcucg1b7uk t252 = gm_l27;
                            gm_tkn42u7na3t81 t253 = gm_f_else_join_ri264ji((void *)NULL, cx, NULL, t249, t250, t251, t252);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l42 = t253;
                            uint8_t t254 = (uint8_t)((((uint8_t *)&gm_l42))[4] != 0);
                            if (!t254) {
                                goto gm_lb37;
                            }
                            gm_t88rcucg1b7uk t255 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l42));
                            gm_l31 = t255;
                            void * t256 = gm_l0;
                            void * t257 = gm_l8;
                            gm_t88rcucg1b7uk t258 = gm_l31;
                            void * t259 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t256, t257, t258);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l8 = t259;
                            gm_t88rcucg1b7uk t260 = gm_l27;
                            gm_l30 = t260;
                            goto gm_lb36;
                        }
gm_lb37:;
                        void * t261 = gm_l0;
                        void * t262 = gm_l26;
                        gm_t88rcucg1b7uk t263 = gm_l11;
                        void * t264 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t261, t262, t263);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l26 = t264;
                    }
gm_lb36:;
                }
            }
gm_lb31:;
        }
    }
    {
        gm_t88rcucg1b7uk t265 = gm_l30;
        void * t266 = gm_l8;
        gm_t9805qtonbsag t267 = gm_l18;
        void * t268 = gm_l26;
        gm_t3dcoc7077t1q t269;
        GM_ST(void *, ((uint8_t *)&t269 + 0), t266);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t269 + 8), t267);
        GM_ST(void *, ((uint8_t *)&t269 + 16), t268);
        gm_tl874t2atnlh3 t270 = gm_l6;
        gm_tmun1frmr8p8u t271;
        memset(&t271, 0, sizeof t271);
        GM_ST(uint8_t, ((uint8_t *)&t271 + 0), ((uint8_t)40ULL));
        GM_ST(gm_t3dcoc7077t1q, ((uint8_t *)&t271 + 8), t269);
        void * t272 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t265, &t271, t270);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t272;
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
extern __attribute__((aligned(4))) void * gm_f_else_expr_5lgn2qp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3, gm_tkn42u7na3t81 a4, gm_tl874t2atnlh3 a5);
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_else_join_ri264ji(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_else_join_ri264ji F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* lt */
    gm_t88rcucg1b7uk gm_l2; /* present */
    gm_t88rcucg1b7uk gm_l3; /* rt */
    void * gm_l4; /* tys */
    gm_t88rcucg1b7uk gm_l5; /* e */
    GM_STACK_CHECK(&F, 328u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    gm_th2lqbo77pvsc gm_l10;
    gm_t53at80pfdus3 gm_l11;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    void * t9 = (void *)(((uint8_t *)t8) + 8);
    gm_l4 = t9;
    void * t10 = gm_l4;
    gm_t88rcucg1b7uk t11 = gm_l3;
    uint8_t t12 = gm_f_has_infer_3o82a0b(t10, GM_CONV(gm_csguankko4lmhd, t11));
    if (t12) {
        gm_l8 = ((uint8_t)1);
    } else {
        void * t13 = gm_l4;
        gm_t88rcucg1b7uk t14 = gm_l2;
        uint8_t t15 = gm_f_has_infer_3o82a0b(t13, GM_CONV(gm_csguankko4lmhd, t14));
        gm_l8 = t15;
    }
    uint8_t t16 = gm_l8;
    if (t16) {
        gm_l7 = ((uint8_t)1);
    } else {
        void * t17 = gm_l4;
        gm_t88rcucg1b7uk t18 = gm_l3;
        uint8_t t19 = gm_f_is_error_8k27gd1(t17, GM_CONV(gm_csguankko4lmhd, t18));
        gm_l7 = t19;
    }
    uint8_t t20 = gm_l7;
    if (t20) {
        gm_l6 = ((uint8_t)1);
    } else {
        void * t21 = gm_l0;
        gm_t88rcucg1b7uk t22 = gm_l3;
        gm_t88rcucg1b7uk t23 = gm_l2;
        gm_f_coercion_steps_ibqvhta((void *)&gm_l10, (void *)NULL, cx, NULL, t21, t22, t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
                if (t24) {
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
            gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 257, 75);
        }
gm_lb1:;
        uint8_t t25 = gm_l9;
        gm_l6 = t25;
    }
    uint8_t t26 = gm_l6;
    if (t26) {
        gm_tkn42u7na3t81 t27;
        memset(&t27, 0, sizeof t27);
        F.ret = t27;
        goto gm_fret;
    }
    void * t28 = gm_l0;
    void * t29 = GM_LD(void *, ((uint8_t *)t28));
    gm_t88rcucg1b7uk t30 = gm_l2;
    gm_t88rcucg1b7uk t31 = gm_l3;
    uint8_t t32 = gm_f_adds_const_e6d4bkb(t29, GM_CONV(gm_csguankko4lmhd, t30), GM_CONV(gm_csguankko4lmhd, t31));
    uint8_t t33 = (uint8_t)!t32;
    if (t33) {
        gm_tkn42u7na3t81 t34;
        memset(&t34, 0, sizeof t34);
        F.ret = t34;
        goto gm_fret;
    }
    {
        {
            void * t35 = gm_l4;
            gm_t88rcucg1b7uk t36 = gm_l1;
            gm_f_kind_jcnt4hm((void *)&gm_l11, t35, GM_CONV(gm_csguankko4lmhd, t36));
            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
            uint8_t t38 = (uint8_t)(t37 == ((uint8_t)14ULL));
            if (!t38) {
                goto gm_lb5;
            }
            gm_t88rcucg1b7uk t39 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l11) + 8));
            gm_l5 = t39;
            void * t40 = gm_l4;
            gm_t88rcucg1b7uk t41 = gm_l5;
            gm_t88rcucg1b7uk t42 = gm_l3;
            gm_t88rcucg1b7uk t43 = gm_f_result_o9ras10((void *)NULL, cx, NULL, t40, t41, t42);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tkn42u7na3t81 t44;
            GM_ST(uint8_t, (uint8_t *)&t44 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t44 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t44), t43);
            ((uint8_t *)&t44)[4] = 1;
            F.ret = t44;
            goto gm_fret;
        }
gm_lb5:;
    }
gm_lb4:;
    void * t45 = gm_l4;
    gm_t88rcucg1b7uk t46 = gm_l3;
    gm_t88rcucg1b7uk t47 = gm_f_optional_rh6okj3((void *)NULL, cx, NULL, t45, t46);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tkn42u7na3t81 t48;
    GM_ST(uint8_t, (uint8_t *)&t48 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t48 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t48), t47);
    ((uint8_t *)&t48)[4] = 1;
    F.ret = t48;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_lift_variant_ptko7np(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_lift_variant_ptko7np F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* f */
    gm_tep2drsl9408b gm_l3; /* uv */
    gm_t9805qtonbsag gm_l4; /* found */
    int32_t gm_l5; /* count */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    gm_t88rcucg1b7uk gm_l10; /* p */
    GM_STACK_CHECK(&F, 986u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tdlpv0q69lov1 gm_l11;
    gm_t3l8idb2m6c1r gm_l12;
    uint32_t gm_l13;
    {
        void * t9 = gm_l0;
        void * t10 = GM_LD(void *, ((uint8_t *)t9));
        gm_t88rcucg1b7uk t11 = gm_l2;
        gm_f_union_variants_a7khaqp((void *)&gm_l11, t10, GM_CONV(gm_csguankko4lmhd, t11));
    }
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l11))[24] != 0);
    if (t12) {
        memmove(((uint8_t *)&gm_l3), ((uint8_t *)&gm_l11), 24);
    } else {
        void * t13 = gm_l0;
        gm_t88rcucg1b7uk t14 = gm_l1;
        gm_b16_8 t15 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t13, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t16 = gm_l0;
        gm_t88rcucg1b7uk t17 = gm_l2;
        gm_b16_8 t18 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t19;
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 0), t15);
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 16), t18);
        gm_b16_8 t20 = gm_f_format_pev5add((void *)NULL, cx, NULL, &t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 0), ((uint8_t)2ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 8), t21);
        goto gm_fdone;
    }
    gm_t9805qtonbsag t22;
    memset(&t22, 0, sizeof t22);
    gm_l4 = t22;
    gm_l5 = ((int32_t)0LL);
    gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
    gm_l6 = t24;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t25 = gm_l7;
            uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t27 = (t25 < t26);
            if (!t27) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t28 = gm_l7;
                    void * t29 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint64_t t31 = gm_l7;
                    gm_tckdobunaulee t32 = GM_LD(gm_tckdobunaulee, (((uint8_t *)t29) + (uintptr_t)t31 * 72));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l12 + 0), t28);
                    GM_ST(gm_tckdobunaulee, ((uint8_t *)&gm_l12 + 8), t32);
                }
                {
                    {
                        uint64_t t33 = GM_LD(uint64_t, ((uint8_t *)&gm_l12));
                        gm_l8 = t33;
                        memmove(((uint8_t *)&F.l9), (((uint8_t *)&gm_l12) + 8), 72);
                        {
                            {
                                uint8_t t34 = (uint8_t)(((((uint8_t *)&F.l9) + 16))[4] != 0);
                                if (!t34) {
                                    goto gm_lb7;
                                }
                                gm_t88rcucg1b7uk t35 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 16));
                                gm_l10 = t35;
                                gm_t88rcucg1b7uk t36 = gm_l10;
                                gm_t88rcucg1b7uk t37 = gm_l1;
                                uint8_t t38 = (gm_eq9m6mvtmgde(((uint8_t *)&t36), ((uint8_t *)&t37)));
                                if (!t38) {
                                    goto gm_lb7;
                                }
                                int32_t t39 = gm_l5;
                                uint8_t t40 = ((t39 == ((int32_t)0LL)));
                                if (t40) {
                                    uint64_t t41 = gm_l8;
                                    if (!((uint64_t)(t41) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src2955num0q9tm, 345, 37);
                                    uint32_t t42 = (uint32_t)t41;
                                    gm_t9805qtonbsag t43;
                                    GM_ST(uint8_t, (uint8_t *)&t43 + 5, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t43 + 6, 0);
                                    GM_ST(uint32_t, ((uint8_t *)&t43), t42);
                                    ((uint8_t *)&t43)[4] = 1;
                                    gm_l4 = t43;
                                }
                                int32_t t44 = gm_l5;
                                int32_t r45; bool o46 = __builtin_add_overflow(t44, ((int32_t)1LL), &r45);
                                if (o46) gm_trap("integer overflow in `+`", gm_src2955num0q9tm, 346, 13);
                                int32_t t47 = r45;
                                gm_l5 = t47;
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 343, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t48 = gm_l7;
            uint64_t r49; bool o50 = __builtin_add_overflow(t48, ((uint64_t)1ULL), &r49);
            uint64_t t51 = r49;
            gm_l7 = t51;
        }
    }
gm_lb1:;
    void * t52 = gm_l0;
    void * t53 = GM_LD(void *, ((uint8_t *)t52));
    gm_t88rcucg1b7uk t54 = gm_l2;
    gm_t88rcucg1b7uk t55 = gm_l1;
    uint8_t t56 = gm_f_spreads_ab0i9cv(t53, GM_CONV(gm_csguankko4lmhd, t54), GM_CONV(gm_csguankko4lmhd, t55));
    if (t56) {
        int32_t t57 = gm_l5;
        uint8_t t58 = ((t57 == ((int32_t)0LL)));
        if (t58) {
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 16, 0);
            GM_ST(uint8_t, ((uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 0), ((uint8_t)1ULL));
            goto gm_fdone;
        }
        {
            void * t59 = gm_l0;
            gm_t88rcucg1b7uk t60 = gm_l2;
            gm_b16_8 t61 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t59, t60);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t62 = gm_l0;
            gm_t88rcucg1b7uk t63 = gm_l1;
            gm_b16_8 t64 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t62, t63);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t6j6smj7qoctu t65;
            GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t61);
            GM_ST(gm_b16_8, ((uint8_t *)&t65 + 16), t64);
            gm_b16_8 t66 = gm_f_format_cgn9ilb((void *)NULL, cx, NULL, &t65);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&t66));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 0), ((uint8_t)2ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 8), t67);
            goto gm_fdone;
        }
    }
    int32_t t68 = gm_l5;
    uint8_t t69 = ((t68 == ((int32_t)1LL)));
    if (t69) {
        uint8_t t70 = (uint8_t)((((uint8_t *)&gm_l4))[4] != 0);
        if (t70) {
            uint32_t t71 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
            gm_l13 = t71;
        } else {
            gm_l13 = ((uint32_t)0ULL);
        }
        uint32_t t72 = gm_l13;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 16, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 8), t72);
        goto gm_fdone;
    }
    int32_t t73 = gm_l5;
    uint8_t t74 = ((t73 == ((int32_t)0LL)));
    if (t74) {
        void * t75 = gm_l0;
        gm_t88rcucg1b7uk t76 = gm_l2;
        gm_b16_8 t77 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t75, t76);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t78 = gm_l0;
        gm_t88rcucg1b7uk t79 = gm_l1;
        gm_b16_8 t80 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t78, t79);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t81;
        GM_ST(gm_b16_8, ((uint8_t *)&t81 + 0), t77);
        GM_ST(gm_b16_8, ((uint8_t *)&t81 + 16), t80);
        gm_b16_8 t82 = gm_f_format_voqg5cl((void *)NULL, cx, NULL, &t81);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&t82));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 0), ((uint8_t)2ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 8), t83);
        goto gm_fdone;
    }
    {
        void * t84 = gm_l0;
        gm_t88rcucg1b7uk t85 = gm_l2;
        gm_b16_8 t86 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t84, t85);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t87 = gm_l0;
        gm_t88rcucg1b7uk t88 = gm_l1;
        gm_b16_8 t89 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t87, t88);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t90;
        GM_ST(gm_b16_8, ((uint8_t *)&t90 + 0), t86);
        GM_ST(gm_b16_8, ((uint8_t *)&t90 + 16), t89);
        gm_b16_8 t91 = gm_f_format_fl4q4sd((void *)NULL, cx, NULL, &t90);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t92 = GM_LD(gm_b16_8, ((uint8_t *)&t91));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 0), ((uint8_t)2ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tvbp5g7fh5fh0 *)gm_out) + 8), t92);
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
__attribute__((aligned(4))) void * gm_f_make_err_expr_6arm2q7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_make_err_expr_6arm2q7 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* operand */
    gm_tkn42u7na3t81 gm_l2; /* expect */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_t88rcucg1b7uk gm_l5; /* x */
    gm_t88rcucg1b7uk gm_l6; /* t */
    gm_t88rcucg1b7uk gm_l7; /* err */
    void * gm_l8; /* v */
    gm_t88rcucg1b7uk gm_l9; /* vt */
    uint32_t gm_l10; /* i */
    gm_b16_8 gm_l11; /* hint */
    GM_STACK_CHECK(&F, 1013u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t53at80pfdus3 gm_l12;
    uint8_t gm_l13;
    gm_th2lqbo77pvsc gm_l14;
    gm_tvbp5g7fh5fh0 gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    void * t18 = gm_l0;
    void * t19 = GM_LD(void *, ((uint8_t *)t18));
    void * t20 = (void *)(((uint8_t *)t19) + 8);
    gm_l4 = t20;
    {
        {
            uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l2))[4] != 0);
            if (!t21) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l2));
            gm_l5 = t22;
            void * t23 = gm_l0;
            void * t24 = (void *)(((uint8_t *)t23) + 96);
            void * t25 = gm_l4;
            gm_t88rcucg1b7uk t26 = gm_l5;
            gm_t88rcucg1b7uk t27 = gm_f_shallow_8ur803a((void *)NULL, cx, NULL, t24, t25, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t27;
            {
                {
                    {
                        void * t28 = gm_l4;
                        gm_t88rcucg1b7uk t29 = gm_l6;
                        gm_f_kind_jcnt4hm((void *)&gm_l12, t28, GM_CONV(gm_csguankko4lmhd, t29));
                    }
                    uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                    uint8_t t31 = (uint8_t)(t30 == ((uint8_t)14ULL));
                    if (!t31) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t32 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l12) + 8));
                    gm_l7 = t32;
                    void * t33 = gm_l0;
                    void * t34 = gm_l1;
                    gm_t88rcucg1b7uk t35 = gm_l7;
                    gm_tkn42u7na3t81 t36;
                    GM_ST(uint8_t, (uint8_t *)&t36 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t36 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t36), t35);
                    ((uint8_t *)&t36)[4] = 1;
                    void * t37 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t33, t34, t36);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l8 = t37;
                    void * t38 = gm_l0;
                    void * t39 = (void *)(((uint8_t *)t38) + 96);
                    void * t40 = gm_l0;
                    void * t41 = GM_LD(void *, ((uint8_t *)t40));
                    void * t42 = gm_l8;
                    gm_t88rcucg1b7uk t43 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t42));
                    gm_t88rcucg1b7uk t44 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t39, t41, t43);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l9 = t44;
                    {
                        {
                            void * t45 = gm_l4;
                            gm_t88rcucg1b7uk t46 = gm_l9;
                            uint8_t t47 = gm_f_has_infer_3o82a0b(t45, GM_CONV(gm_csguankko4lmhd, t46));
                            uint8_t t48 = (uint8_t)!t47;
                            if (!t48) {
                                goto gm_lb6;
                            }
                            gm_t88rcucg1b7uk t49 = gm_l9;
                            gm_t88rcucg1b7uk t50 = gm_l7;
                            uint8_t t51 = (!gm_eq9m6mvtmgde(((uint8_t *)&t49), ((uint8_t *)&t50)));
                            if (!t51) {
                                goto gm_lb6;
                            }
                            {
                                void * t52 = gm_l0;
                                gm_t88rcucg1b7uk t53 = gm_l9;
                                gm_t88rcucg1b7uk t54 = gm_l7;
                                gm_f_coercion_steps_ibqvhta((void *)&gm_l14, (void *)NULL, cx, NULL, t52, t53, t54);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                {
                                    uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
                                    if (t55) {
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
                                gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 367, 60);
                            }
gm_lb7:;
                            uint8_t t56 = gm_l13;
                            if (!t56) {
                                goto gm_lb6;
                            }
                            {
                                void * t57 = gm_l0;
                                gm_t88rcucg1b7uk t58 = gm_l9;
                                gm_t88rcucg1b7uk t59 = gm_l7;
                                gm_f_lift_variant_ptko7np((void *)&gm_l15, (void *)NULL, cx, NULL, t57, t58, t59);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                {
                                    uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                                    uint8_t t61 = (uint8_t)(t60 == ((uint8_t)0ULL));
                                    if (!t61) {
                                        goto gm_lb11;
                                    }
                                    uint32_t t62 = GM_LD(uint32_t, (((uint8_t *)&gm_l15) + 8));
                                    gm_l10 = t62;
                                    gm_t88rcucg1b7uk t63 = gm_l7;
                                    uint32_t t64 = gm_l10;
                                    void * t65 = gm_l8;
                                    gm_ttggq7ng4kp3p t66;
                                    GM_ST(uint32_t, (uint8_t *)&t66 + 4, 0);
                                    GM_ST(uint32_t, ((uint8_t *)&t66 + 0), t64);
                                    GM_ST(void *, ((uint8_t *)&t66 + 8), t65);
                                    gm_tl874t2atnlh3 t67 = gm_l3;
                                    gm_tmun1frmr8p8u t68;
                                    memset(&t68, 0, sizeof t68);
                                    GM_ST(uint8_t, ((uint8_t *)&t68 + 0), ((uint8_t)37ULL));
                                    GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t68 + 8), t66);
                                    void * t69 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t63, &t68, t67);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l8 = t69;
                                    goto gm_lb10;
                                }
gm_lb11:;
                                {
                                    uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                                    uint8_t t71 = (uint8_t)(t70 == ((uint8_t)1ULL));
                                    if (!t71) {
                                        goto gm_lb12;
                                    }
                                    gm_t88rcucg1b7uk t72 = gm_l7;
                                    void * t73 = gm_l8;
                                    gm_tmn7n0n9raou5 t74;
                                    GM_ST(uint8_t, (uint8_t *)&t74 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t74 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t74 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)5ULL));
                                    gm_t8jsc4n9vp2ib t75;
                                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t75 + 0), t74);
                                    GM_ST(void *, ((uint8_t *)&t75 + 8), t73);
                                    gm_tl874t2atnlh3 t76 = gm_l3;
                                    gm_tmun1frmr8p8u t77;
                                    memset(&t77, 0, sizeof t77);
                                    GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)31ULL));
                                    GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t77 + 8), t75);
                                    void * t78 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t72, &t77, t76);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l8 = t78;
                                    goto gm_lb10;
                                }
gm_lb12:;
                                {
                                    uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                                    uint8_t t80 = (uint8_t)(t79 == ((uint8_t)2ULL));
                                    if (!t80) {
                                        goto gm_lb13;
                                    }
                                    void * t81 = gm_l0;
                                    void * t82 = gm_l8;
                                    gm_t88rcucg1b7uk t83 = gm_l7;
                                    void * t84 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t81, t82, t83);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l8 = t84;
                                    goto gm_lb10;
                                }
gm_lb13:;
                                gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 368, 17);
                            }
gm_lb10:;
                            goto gm_lb5;
                        }
gm_lb6:;
                        void * t85 = gm_l0;
                        void * t86 = gm_l8;
                        gm_t88rcucg1b7uk t87 = gm_l7;
                        void * t88 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t85, t86, t87);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l8 = t88;
                    }
gm_lb5:;
                    {
                        gm_t88rcucg1b7uk t89 = gm_l6;
                        void * t90 = gm_l8;
                        gm_tl874t2atnlh3 t91 = gm_l3;
                        gm_tmun1frmr8p8u t92;
                        memset(&t92, 0, sizeof t92);
                        GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)38ULL));
                        GM_ST(void *, ((uint8_t *)&t92 + 8), t90);
                        void * t93 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t89, &t92, t91);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t93;
                        goto gm_fret;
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
    gm_b16_8 t94;
    GM_ST(void *, (uint8_t *)&t94, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(0));
    gm_l11 = t94;
    {
        {
            uint8_t t95 = (uint8_t)((((uint8_t *)&gm_l2))[4] != 0);
            if (t95) {
                goto gm_lb15;
            }
            gm_l17 = ((uint8_t)1);
            goto gm_lb14;
        }
gm_lb15:;
        {
            gm_l17 = ((uint8_t)0);
            goto gm_lb14;
        }
gm_lb16:;
        gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 380, 8);
    }
gm_lb14:;
    uint8_t t96 = gm_l17;
    if (t96) {
        gm_l16 = ((uint8_t)1);
    } else {
        gm_tkn42u7na3t81 t97 = gm_l2;
        void * t98 = gm_l4;
        gm_t88rcucg1b7uk t99 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t98);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tkn42u7na3t81 t100;
        GM_ST(uint8_t, (uint8_t *)&t100 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t100 + 6, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t100), t99);
        ((uint8_t *)&t100)[4] = 1;
        uint8_t t101 = (gm_eqs65r2l0loh(((uint8_t *)&t97), ((uint8_t *)&t100)));
        gm_l16 = t101;
    }
    uint8_t t102 = gm_l16;
    if (t102) {
        gm_b16_8 t103;
        GM_ST(void *, (uint8_t *)&t103, (void *)(gm_stvgh52bfcgit));
        GM_ST(uintptr_t, (uint8_t *)&t103 + 8, (uintptr_t)(51));
        gm_l11 = t103;
    }
    void * t104 = gm_l0;
    gm_tl874t2atnlh3 t105 = gm_l3;
    gm_b16_8 t106 = gm_l11;
    gm_tnpifv20irnph t107;
    GM_ST(gm_b16_8, ((uint8_t *)&t107 + 0), t106);
    gm_b16_8 t108 = gm_f_format_avnkm9g((void *)NULL, cx, NULL, t107);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t109 = GM_LD(gm_b16_8, ((uint8_t *)&t108));
    gm_b0_1 t110 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t104, t105, t109);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t111 = gm_l0;
    void * t112 = GM_LD(void *, ((uint8_t *)t111));
    gm_tl874t2atnlh3 t113 = gm_l3;
    void * t114 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t112, t113);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t114;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_opt_chain_mvq5hci(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_opt_chain_mvq5hci F;
    void * gm_l0; /* cx */
    void * gm_l1; /* body */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* tys */
    uint64_t gm_l4; /* first */
    void * gm_l5; /* b */
    gm_t88rcucg1b7uk gm_l7; /* bt */
    uint8_t gm_l8; /* plain */
    gm_t88rcucg1b7uk gm_l9; /* ty */
    void * gm_l10; /* value */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_ttggq7ng4kp3p gm_l13; /* l */
    gm_t88rcucg1b7uk gm_l15; /* inner */
    void * gm_l16; /* pat */
    void * gm_l18; /* absent */
    GM_STACK_CHECK(&F, 1547u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t3iij9q7ksg41 gm_l19;
    uint8_t gm_l20;
    gm_t88rcucg1b7uk gm_l21;
    uint8_t gm_l22;
    gm_t53at80pfdus3 gm_l23;
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    void * t17 = (void *)(((uint8_t *)t16) + 8);
    gm_l3 = t17;
    void * t18 = gm_l0;
    uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t18) + 424) + 8));
    gm_l4 = t19;
    void * t20 = gm_l0;
    void * t21 = gm_l1;
    gm_tkn42u7na3t81 t22;
    memset(&t22, 0, sizeof t22);
    void * t23 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t20, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t23;
    gm_trqfvmjtt4sij t24;
    gm_f_list_dktpmml((void *)&t24, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l6 = t24;
    {
        for (;;) {
            void * t25 = gm_l0;
            uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t25) + 424) + 8));
            uint64_t t27 = gm_l4;
            uint8_t t28 = (t26 > t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                void * t29 = (void *)((uint8_t *)&F.l6);
                void * t30 = gm_l0;
                void * t31 = (void *)(((uint8_t *)t30) + 424);
                gm_f_pop_f5aeunc((void *)&gm_l19, t31);
                uint8_t t32 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
                if (!t32) gm_trap("unwrap of null", gm_src2955num0q9tm, 39, 51);
                gm_ttggq7ng4kp3p t33 = GM_LD(gm_ttggq7ng4kp3p, ((uint8_t *)&gm_l19));
                gm_b0_1 t34 = gm_f_push_7m9fr84((void *)NULL, cx, NULL, t29, t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t35 = gm_l0;
    void * t36 = (void *)(((uint8_t *)t35) + 96);
    void * t37 = gm_l0;
    void * t38 = GM_LD(void *, ((uint8_t *)t37));
    void * t39 = gm_l5;
    gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t39));
    gm_t88rcucg1b7uk t41 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t36, t38, t40);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t41;
    void * t42 = gm_l3;
    gm_t88rcucg1b7uk t43 = gm_l7;
    uint8_t t44 = gm_f_is_error_8k27gd1(t42, GM_CONV(gm_csguankko4lmhd, t43));
    if (t44) {
        void * t45 = gm_l5;
        F.ret = t45;
        goto gm_fret;
    }
    void * t46 = gm_l3;
    gm_t88rcucg1b7uk t47 = gm_l7;
    uint8_t t48 = gm_f_is_unit_n83ttnb(t46, GM_CONV(gm_csguankko4lmhd, t47));
    if (t48) {
        gm_l20 = ((uint8_t)1);
    } else {
        void * t49 = gm_l3;
        gm_t88rcucg1b7uk t50 = gm_l7;
        gm_t53at80pfdus3 t51;
        gm_f_kind_jcnt4hm((void *)&t51, t49, GM_CONV(gm_csguankko4lmhd, t50));
        uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&t51) + 0));
        uint8_t t53 = (uint8_t)((t52 == ((uint8_t)5ULL)));
        gm_t53at80pfdus3 t54;
        memset(&t54, 0, sizeof t54);
        GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)5ULL));
        gm_l20 = t53;
    }
    uint8_t t55 = gm_l20;
    gm_l8 = t55;
    uint8_t t56 = gm_l8;
    if (t56) {
        void * t57 = gm_l3;
        gm_t88rcucg1b7uk t58 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t57);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t58;
    } else {
        void * t59 = gm_l3;
        gm_t88rcucg1b7uk t60 = gm_l7;
        gm_f_kind_jcnt4hm((void *)&gm_l23, t59, GM_CONV(gm_csguankko4lmhd, t60));
        {
            {
                uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                uint8_t t62 = (uint8_t)(t61 == ((uint8_t)13ULL));
                if (!t62) {
                    goto gm_lb5;
                }
                gm_l22 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb5:;
            {
                gm_l22 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 43, 43);
        }
gm_lb4:;
        uint8_t t63 = gm_l22;
        if (t63) {
            gm_t88rcucg1b7uk t64 = gm_l7;
            gm_l21 = t64;
        } else {
            void * t65 = gm_l3;
            gm_t88rcucg1b7uk t66 = gm_l7;
            gm_t88rcucg1b7uk t67 = gm_f_optional_rh6okj3((void *)NULL, cx, NULL, t65, t66);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l21 = t67;
        }
        gm_t88rcucg1b7uk t68 = gm_l21;
        gm_l9 = t68;
    }
    uint8_t t69 = gm_l8;
    if (t69) {
        void * t70 = gm_l5;
        gm_l10 = t70;
    } else {
        void * t71 = gm_l0;
        void * t72 = gm_l5;
        gm_t88rcucg1b7uk t73 = gm_l9;
        void * t74 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t71, t72, t73);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t74;
    }
    gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
    gm_l11 = t75;
    gm_l12 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t76 = gm_l12;
            uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
            uint8_t t78 = (t76 < t77);
            if (!t78) {
                goto gm_lb7;
            }
            {
                void * t79 = GM_LD(void *, ((uint8_t *)&gm_l11));
                uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint64_t t81 = gm_l12;
                {
                    {
                        gm_ttggq7ng4kp3p t82 = GM_LD(gm_ttggq7ng4kp3p, (((uint8_t *)t79) + (uintptr_t)t81 * 16));
                        gm_l13 = t82;
                        void * t83 = gm_l0;
                        void * t84 = GM_LD(void *, ((uint8_t *)t83));
                        void * t85 = (void *)(((uint8_t *)t84) + 8);
                        void * t86 = gm_l0;
                        void * t87 = (void *)(((uint8_t *)t86) + 96);
                        void * t88 = gm_l0;
                        void * t89 = GM_LD(void *, ((uint8_t *)t88));
                        void * t90 = GM_LD(void *, (((uint8_t *)&gm_l13) + 8));
                        gm_t88rcucg1b7uk t91 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t90));
                        gm_t88rcucg1b7uk t92 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t87, t89, t91);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_kind_jcnt4hm((void *)&F.l14, t85, GM_CONV(gm_csguankko4lmhd, t92));
                        {
                            {
                                uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&F.l14) + 0));
                                uint8_t t94 = (uint8_t)(t93 == ((uint8_t)13ULL));
                                if (!t94) {
                                    goto gm_lb13;
                                }
                                gm_t88rcucg1b7uk t95 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l14) + 8));
                                gm_l15 = t95;
                                {
                                    void * t96 = GM_LD(void *, (((uint8_t *)&gm_l13) + 8));
                                    gm_t88rcucg1b7uk t97 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t96));
                                    gm_t88rcucg1b7uk t98 = gm_l15;
                                    uint32_t t99 = GM_LD(uint32_t, ((uint8_t *)&gm_l13));
                                    gm_tl874t2atnlh3 t100 = gm_l2;
                                    gm_tb38v5s9j1r32 t101;
                                    memset(&t101, 0, sizeof t101);
                                    GM_ST(uint8_t, ((uint8_t *)&t101 + 0), ((uint8_t)1ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t101 + 8), t99);
                                    void * t102 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t98, &t101, t100);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tl874t2atnlh3 t103 = gm_l2;
                                    gm_tb38v5s9j1r32 t104;
                                    memset(&t104, 0, sizeof t104);
                                    GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)5ULL));
                                    GM_ST(void *, ((uint8_t *)&t104 + 8), t102);
                                    void * t105 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t97, &t104, t103);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l16 = t105;
                                }
                                {
                                    gm_trqfvmjtt4sij t106;
                                    gm_f_list_v5d1o9b_2((void *)&t106, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l17 = t106;
                                }
                                {
                                    void * t107 = (void *)((uint8_t *)&F.l17);
                                    void * t108 = gm_l16;
                                    void * t109 = GM_LD(void *, (((uint8_t *)&gm_l13) + 8));
                                    gm_t3mf58gv9kf3n t110;
                                    GM_ST(void *, ((uint8_t *)&t110 + 0), t108);
                                    GM_ST(void *, ((uint8_t *)&t110 + 8), t109);
                                    gm_tlr9dp305htm7 t111;
                                    GM_ST(uint8_t, (uint8_t *)&t111 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t111 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t111 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t111 + 0), ((uint8_t)1ULL));
                                    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t111 + 8), t110);
                                    gm_b0_1 t112 = gm_f_push_eb7kbhp_2((void *)NULL, cx, NULL, t107, &t111);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t113 = gm_l8;
                                if (t113) {
                                    void * t114 = gm_l0;
                                    void * t115 = GM_LD(void *, ((uint8_t *)t114));
                                    gm_tl874t2atnlh3 t116 = gm_l2;
                                    void * t117 = gm_f_unit_ohk62mc((void *)NULL, cx, NULL, t115, t116);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l18 = t117;
                                } else {
                                    gm_t88rcucg1b7uk t118 = gm_l9;
                                    gm_tl874t2atnlh3 t119 = gm_l2;
                                    gm_tmun1frmr8p8u t120;
                                    memset(&t120, 0, sizeof t120);
                                    GM_ST(uint8_t, ((uint8_t *)&t120 + 0), ((uint8_t)6ULL));
                                    void * t121 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t118, &t120, t119);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l18 = t121;
                                }
                                {
                                    gm_t88rcucg1b7uk t122 = gm_l9;
                                    gm_b16_8 t123 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                                    void * t124 = gm_l10;
                                    void * t125 = gm_l18;
                                    gm_trl2khmuphncd t126;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t126 + 0), t123);
                                    GM_ST(void *, ((uint8_t *)&t126 + 16), t124);
                                    GM_ST(void *, ((uint8_t *)&t126 + 24), t125);
                                    gm_tl874t2atnlh3 t127 = gm_l2;
                                    gm_tmun1frmr8p8u t128;
                                    GM_ST(uint8_t, (uint8_t *)&t128 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t128 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t128 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t128 + 40, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t128 + 48, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t128 + 56, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)46ULL));
                                    GM_ST(gm_trl2khmuphncd, ((uint8_t *)&t128 + 8), t126);
                                    void * t129 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t122, &t128, t127);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l10 = t129;
                                }
                                goto gm_lb12;
                            }
gm_lb13:;
                            goto gm_lb9;
                        }
gm_lb12:;
                        goto gm_lb10;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 47, 5);
                }
gm_lb10:;
            }
gm_lb9:;
            uint64_t t130 = gm_l12;
            uint64_t r131; bool o132 = __builtin_add_overflow(t130, ((uint64_t)1ULL), &r131);
            uint64_t t133 = r131;
            gm_l12 = t133;
        }
    }
gm_lb7:;
    void * t134 = gm_l10;
    F.ret = t134;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_opt_link_hifqrcf(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_opt_link_hifqrcf F;
    void * gm_l0; /* cx */
    void * gm_l1; /* inner */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* v */
    gm_t88rcucg1b7uk gm_l4; /* t */
    gm_t88rcucg1b7uk gm_l5; /* x */
    uint32_t gm_l6; /* local */
    GM_STACK_CHECK(&F, 734u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l7;
    gm_t53at80pfdus3 gm_l8;
    void * t7 = gm_l0;
    void * t8 = gm_l1;
    gm_tkn42u7na3t81 t9;
    memset(&t9, 0, sizeof t9);
    void * t10 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t7, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t10;
    void * t11 = gm_l0;
    void * t12 = (void *)(((uint8_t *)t11) + 96);
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, ((uint8_t *)t13));
    void * t15 = gm_l3;
    gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t15));
    gm_t88rcucg1b7uk t17 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t12, t14, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t17;
    void * t18 = gm_l0;
    void * t19 = GM_LD(void *, ((uint8_t *)t18));
    void * t20 = (void *)(((uint8_t *)t19) + 8);
    gm_t88rcucg1b7uk t21 = gm_l4;
    gm_f_kind_jcnt4hm((void *)&gm_l8, t20, GM_CONV(gm_csguankko4lmhd, t21));
    {
        {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)13ULL));
            if (!t23) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l8) + 8));
            gm_l5 = t24;
            void * t25 = gm_l0;
            gm_b16_8 t26;
            GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sc8srtibsqu3o));
            GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(7));
            gm_t88rcucg1b7uk t27 = gm_l5;
            gm_tl874t2atnlh3 t28 = gm_l2;
            uint32_t t29 = gm_f_new_local_003h9es((void *)NULL, cx, NULL, t25, t26, t27, ((uint8_t)0), t28);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t29;
            void * t30 = gm_l0;
            void * t31 = (void *)(((uint8_t *)t30) + 424);
            uint32_t t32 = gm_l6;
            void * t33 = gm_l3;
            gm_ttggq7ng4kp3p t34;
            GM_ST(uint32_t, (uint8_t *)&t34 + 4, 0);
            GM_ST(uint32_t, ((uint8_t *)&t34 + 0), t32);
            GM_ST(void *, ((uint8_t *)&t34 + 8), t33);
            gm_b0_1 t35 = gm_f_push_7m9fr84((void *)NULL, cx, NULL, t31, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t88rcucg1b7uk t36 = gm_l5;
            uint32_t t37 = gm_l6;
            gm_tl874t2atnlh3 t38 = gm_l2;
            gm_tmun1frmr8p8u t39;
            memset(&t39, 0, sizeof t39);
            GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)14ULL));
            GM_ST(uint32_t, ((uint8_t *)&t39 + 8), t37);
            void * t40 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t36, &t39, t38);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t40;
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)26ULL));
            if (!t42) {
                goto gm_lb3;
            }
            void * t43 = gm_l0;
            void * t44 = GM_LD(void *, ((uint8_t *)t43));
            gm_tl874t2atnlh3 t45 = gm_l2;
            void * t46 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t44, t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t46;
            goto gm_fret;
        }
gm_lb3:;
        {
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)14ULL));
            if (!t48) {
                goto gm_lb4;
            }
            void * t49 = gm_l0;
            gm_tl874t2atnlh3 t50 = gm_l2;
            void * t51 = gm_l0;
            gm_t88rcucg1b7uk t52 = gm_l4;
            gm_b16_8 t53 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t51, t52);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t54;
            GM_ST(gm_b16_8, ((uint8_t *)&t54 + 0), t53);
            gm_b16_8 t55 = gm_f_format_1nk8evq((void *)NULL, cx, NULL, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
            gm_b0_1 t57 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t49, t50, t56);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t58 = gm_l0;
            void * t59 = GM_LD(void *, ((uint8_t *)t58));
            gm_tl874t2atnlh3 t60 = gm_l2;
            void * t61 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t59, t60);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t61;
            goto gm_fret;
        }
gm_lb4:;
        {
            void * t62 = gm_l0;
            gm_tl874t2atnlh3 t63 = gm_l2;
            void * t64 = gm_l0;
            gm_t88rcucg1b7uk t65 = gm_l4;
            gm_b16_8 t66 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t64, t65);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t67;
            GM_ST(gm_b16_8, ((uint8_t *)&t67 + 0), t66);
            gm_b16_8 t68 = gm_f_format_6751c4u((void *)NULL, cx, NULL, t67);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
            gm_b0_1 t70 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t62, t63, t69);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t71 = gm_l0;
            void * t72 = GM_LD(void *, ((uint8_t *)t71));
            gm_tl874t2atnlh3 t73 = gm_l2;
            void * t74 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t72, t73);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t74;
            goto gm_fret;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 8, 5);
    }
gm_lb1:;
    void * t75 = gm_l7;
    F.ret = t75;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_try_expr_ntgm5mj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_try_expr_ntgm5mj F;
    void * gm_l0; /* cx */
    void * gm_l1; /* operand */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* tys */
    void * gm_l4; /* v */
    gm_t88rcucg1b7uk gm_l5; /* vt */
    gm_tplpbqf3duvn3 gm_l6; /* target */
    uint32_t gm_l7; /* levels */
    gm_t88rcucg1b7uk gm_l8; /* ret */
    gm_t88rcucg1b7uk gm_l9; /* t */
    gm_t88rcucg1b7uk gm_l10; /* err */
    gm_t88rcucg1b7uk gm_l11; /* ok */
    gm_t88rcucg1b7uk gm_l12; /* f */
    gm_t9805qtonbsag gm_l13; /* lift */
    uint32_t gm_l14; /* i */
    gm_b16_8 gm_l15; /* msg */
    GM_STACK_CHECK(&F, 2490u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t53at80pfdus3 gm_l19;
    uint8_t gm_l20;
    gm_t53at80pfdus3 gm_l21;
    gm_t53at80pfdus3 gm_l22;
    gm_tvbp5g7fh5fh0 gm_l23;
    uint8_t gm_l24;
    gm_t53at80pfdus3 gm_l25;
    uint8_t gm_l26;
    gm_t53at80pfdus3 gm_l27;
    {
        void * t27 = gm_l0;
        uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t27) + 616));
        if (t28) {
            void * t29 = gm_l0;
            gm_tl874t2atnlh3 t30 = gm_l2;
            gm_b16_8 t31;
            GM_ST(void *, (uint8_t *)&t31, (void *)(gm_sr6i6ans386ga));
            GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(44));
            gm_b0_1 t32 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t29, t30, t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t33 = gm_l0;
        void * t34 = GM_LD(void *, ((uint8_t *)t33));
        void * t35 = (void *)(((uint8_t *)t34) + 8);
        gm_l3 = t35;
        void * t36 = gm_l0;
        void * t37 = gm_l1;
        gm_tkn42u7na3t81 t38;
        memset(&t38, 0, sizeof t38);
        void * t39 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t36, t37, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t39;
        void * t40 = gm_l0;
        void * t41 = (void *)(((uint8_t *)t40) + 96);
        void * t42 = gm_l0;
        void * t43 = GM_LD(void *, ((uint8_t *)t42));
        void * t44 = gm_l4;
        gm_t88rcucg1b7uk t45 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t44));
        gm_t88rcucg1b7uk t46 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t41, t43, t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t46;
        void * t47 = gm_l0;
        gm_tplpbqf3duvn3 t48 = gm_f_return_target_ijqt4mp(t47);
        gm_l6 = t48;
        uint32_t t49 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
        gm_l7 = t49;
        void * t50 = gm_l0;
        uint32_t t51 = gm_l7;
        gm_b16_8 t52;
        GM_ST(void *, (uint8_t *)&t52, (void *)(gm_s4fd35uidvgkn));
        GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(3));
        gm_tl874t2atnlh3 t53 = gm_l2;
        gm_b0_1 t54 = gm_f_check_fn_clause_exit_5an7bnc((void *)NULL, cx, NULL, t50, t51, t52, t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                uint32_t t55 = gm_l7;
                uint8_t t56 = (t55 > ((uint32_t)0ULL));
                if (!t56) {
                    goto gm_lb2;
                }
                void * t57 = gm_l0;
                void * t58 = GM_LD(void *, (((uint8_t *)t57) + 672));
                uint64_t t59 = GM_LD(uint64_t, ((((uint8_t *)t57) + 672) + 8));
                void * t60 = gm_l0;
                uint64_t t61 = GM_LD(uint64_t, ((((uint8_t *)t60) + 672) + 8));
                uint32_t t62 = gm_l7;
                uint64_t t63 = (uint64_t)t62;
                uint64_t r64; bool o65 = __builtin_sub_overflow(t61, t63, &r64);
                if (o65) gm_trap("integer overflow in `-`", gm_src2955num0q9tm, 285, 32);
                uint64_t t66 = r64;
                if ((uintptr_t)t66 >= (uintptr_t)(t59)) gm_trap_index((uintptr_t)t66, t59, gm_src2955num0q9tm, 285, 23);
                uint8_t t67 = GM_LD(uint8_t, ((((uint8_t *)t58) + (uintptr_t)t66 * 384) + 169));
                if (!t67) {
                    goto gm_lb2;
                }
                void * t68 = gm_l0;
                gm_tl874t2atnlh3 t69 = gm_l2;
                gm_b16_8 t70;
                GM_ST(void *, (uint8_t *)&t70, (void *)(gm_sv37ng458lg2i));
                GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(49));
                void * t71 = gm_f_unsupported_r3r7qdh((void *)NULL, cx, NULL, t68, t69, t70);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t71;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        gm_t88rcucg1b7uk t72 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 4));
        gm_l8 = t72;
        void * t73 = gm_l3;
        gm_t88rcucg1b7uk t74 = gm_l5;
        gm_f_kind_jcnt4hm((void *)&gm_l19, t73, GM_CONV(gm_csguankko4lmhd, t74));
        {
            {
                uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                uint8_t t76 = (uint8_t)(t75 == ((uint8_t)26ULL));
                if (!t76) {
                    goto gm_lb4;
                }
                void * t77 = gm_l0;
                void * t78 = GM_LD(void *, ((uint8_t *)t77));
                gm_tl874t2atnlh3 t79 = gm_l2;
                void * t80 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t78, t79);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t80;
                goto gm_fret;
            }
gm_lb4:;
            {
                uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                uint8_t t82 = (uint8_t)(t81 == ((uint8_t)13ULL));
                if (!t82) {
                    goto gm_lb5;
                }
                gm_t88rcucg1b7uk t83 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l19) + 8));
                gm_l9 = t83;
                void * t84 = gm_l3;
                gm_t88rcucg1b7uk t85 = gm_l8;
                gm_f_kind_jcnt4hm((void *)&gm_l21, t84, GM_CONV(gm_csguankko4lmhd, t85));
                {
                    {
                        uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                        uint8_t t87 = (uint8_t)(t86 == ((uint8_t)13ULL));
                        if (!t87) {
                            goto gm_lb7;
                        }
                        gm_l20 = ((uint8_t)1);
                        goto gm_lb6;
                    }
gm_lb7:;
                    {
                        gm_l20 = ((uint8_t)0);
                        goto gm_lb6;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 291, 28);
                }
gm_lb6:;
                uint8_t t88 = gm_l20;
                if (t88) {
                    gm_t88rcucg1b7uk t89 = gm_l9;
                    void * t90 = gm_l4;
                    gm_t9805qtonbsag t91;
                    memset(&t91, 0, sizeof t91);
                    uint32_t t92 = gm_l7;
                    gm_t083kd7b1kkag t93;
                    GM_ST(uint32_t, (uint8_t *)&t93 + 20, 0);
                    GM_ST(void *, ((uint8_t *)&t93 + 0), t90);
                    GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t93 + 8), t91);
                    GM_ST(uint32_t, ((uint8_t *)&t93 + 16), t92);
                    gm_tl874t2atnlh3 t94 = gm_l2;
                    gm_tmun1frmr8p8u t95;
                    memset(&t95, 0, sizeof t95);
                    GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)41ULL));
                    GM_ST(gm_t083kd7b1kkag, ((uint8_t *)&t95 + 8), t93);
                    void * t96 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t89, &t95, t94);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t96;
                    goto gm_fret;
                }
                goto gm_lb3;
            }
gm_lb5:;
            {
                uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                uint8_t t98 = (uint8_t)(t97 == ((uint8_t)14ULL));
                if (!t98) {
                    goto gm_lb9;
                }
                gm_t88rcucg1b7uk t99 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l19) + 8));
                gm_l10 = t99;
                gm_t88rcucg1b7uk t100 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l19) + 8) + 4));
                gm_l11 = t100;
                {
                    {
                        {
                            void * t101 = gm_l3;
                            gm_t88rcucg1b7uk t102 = gm_l8;
                            gm_f_kind_jcnt4hm((void *)&gm_l22, t101, GM_CONV(gm_csguankko4lmhd, t102));
                        }
                        uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 0));
                        uint8_t t104 = (uint8_t)(t103 == ((uint8_t)14ULL));
                        if (!t104) {
                            goto gm_lb11;
                        }
                        gm_t88rcucg1b7uk t105 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l22) + 8));
                        gm_l12 = t105;
                        gm_t9805qtonbsag t106;
                        memset(&t106, 0, sizeof t106);
                        gm_l13 = t106;
                        gm_t88rcucg1b7uk t107 = gm_l10;
                        gm_t88rcucg1b7uk t108 = gm_l12;
                        uint8_t t109 = (!gm_eq9m6mvtmgde(((uint8_t *)&t107), ((uint8_t *)&t108)));
                        if (t109) {
                            void * t110 = gm_l0;
                            gm_t88rcucg1b7uk t111 = gm_l10;
                            gm_t88rcucg1b7uk t112 = gm_l12;
                            gm_f_lift_variant_ptko7np((void *)&gm_l23, (void *)NULL, cx, NULL, t110, t111, t112);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                {
                                    uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                                    uint8_t t114 = (uint8_t)(t113 == ((uint8_t)0ULL));
                                    if (!t114) {
                                        goto gm_lb13;
                                    }
                                    uint32_t t115 = GM_LD(uint32_t, (((uint8_t *)&gm_l23) + 8));
                                    gm_l14 = t115;
                                    uint32_t t116 = gm_l14;
                                    gm_t9805qtonbsag t117;
                                    GM_ST(uint8_t, (uint8_t *)&t117 + 5, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t117 + 6, 0);
                                    GM_ST(uint32_t, ((uint8_t *)&t117), t116);
                                    ((uint8_t *)&t117)[4] = 1;
                                    gm_l13 = t117;
                                    goto gm_lb12;
                                }
gm_lb13:;
                                {
                                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                                    uint8_t t119 = (uint8_t)(t118 == ((uint8_t)1ULL));
                                    if (!t119) {
                                        goto gm_lb14;
                                    }
                                    void * t120 = gm_l3;
                                    gm_t88rcucg1b7uk t121 = gm_l12;
                                    gm_t88rcucg1b7uk t122 = gm_l11;
                                    gm_t88rcucg1b7uk t123 = gm_f_result_o9ras10((void *)NULL, cx, NULL, t120, t121, t122);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t124 = gm_l4;
                                    gm_tmn7n0n9raou5 t125;
                                    GM_ST(uint8_t, (uint8_t *)&t125 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t125 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t125 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t125 + 0), ((uint8_t)6ULL));
                                    gm_t8jsc4n9vp2ib t126;
                                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t126 + 0), t125);
                                    GM_ST(void *, ((uint8_t *)&t126 + 8), t124);
                                    void * t127 = gm_l4;
                                    gm_tl874t2atnlh3 t128 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t127) + 72));
                                    gm_tmun1frmr8p8u t129;
                                    memset(&t129, 0, sizeof t129);
                                    GM_ST(uint8_t, ((uint8_t *)&t129 + 0), ((uint8_t)31ULL));
                                    GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t129 + 8), t126);
                                    void * t130 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t123, &t129, t128);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l4 = t130;
                                    goto gm_lb12;
                                }
gm_lb14:;
                                {
                                    uint8_t t131 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                                    uint8_t t132 = (uint8_t)(t131 == ((uint8_t)2ULL));
                                    if (!t132) {
                                        goto gm_lb15;
                                    }
                                    gm_b16_8 t133 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l23) + 8));
                                    gm_l15 = t133;
                                    void * t134 = gm_l0;
                                    gm_tl874t2atnlh3 t135 = gm_l2;
                                    gm_b16_8 t136 = gm_l15;
                                    gm_b0_1 t137 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t134, t135, t136);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb12;
                                }
gm_lb15:;
                                gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 297, 17);
                            }
gm_lb12:;
                        }
                        {
                            gm_t88rcucg1b7uk t138 = gm_l11;
                            void * t139 = gm_l4;
                            gm_t9805qtonbsag t140 = gm_l13;
                            uint32_t t141 = gm_l7;
                            gm_t083kd7b1kkag t142;
                            GM_ST(uint32_t, (uint8_t *)&t142 + 20, 0);
                            GM_ST(void *, ((uint8_t *)&t142 + 0), t139);
                            GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t142 + 8), t140);
                            GM_ST(uint32_t, ((uint8_t *)&t142 + 16), t141);
                            gm_tl874t2atnlh3 t143 = gm_l2;
                            gm_tmun1frmr8p8u t144;
                            memset(&t144, 0, sizeof t144);
                            GM_ST(uint8_t, ((uint8_t *)&t144 + 0), ((uint8_t)41ULL));
                            GM_ST(gm_t083kd7b1kkag, ((uint8_t *)&t144 + 8), t142);
                            void * t145 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t138, &t144, t143);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t145;
                            goto gm_fret;
                        }
                    }
gm_lb11:;
                }
gm_lb10:;
                goto gm_lb3;
            }
gm_lb9:;
            {
                {
                    gm_tl874t2atnlh3 t146 = gm_l2;
                    void * t147 = gm_l0;
                    gm_t88rcucg1b7uk t148 = gm_l5;
                    gm_b16_8 t149 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t147, t148);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t150;
                    GM_ST(gm_b16_8, ((uint8_t *)&t150 + 0), t149);
                    gm_b16_8 t151 = gm_f_format_orf53np((void *)NULL, cx, NULL, t150);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t152 = GM_LD(gm_b16_8, ((uint8_t *)&t151));
                    gm_t4gut2c9fj1kt t153;
                    gm_f_error_s6hn871((void *)&t153, (void *)NULL, cx, NULL, t146, t152);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l16 = t153;
                }
                void * t154 = (void *)((uint8_t *)&F.l16);
                gm_b16_8 t155;
                GM_ST(void *, (uint8_t *)&t155, (void *)(gm_sm9s18g031hkb));
                GM_ST(uintptr_t, (uint8_t *)&t155 + 8, (uintptr_t)(12));
                uint32_t t156 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                uint32_t t157 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
                void * t158 = gm_l1;
                uint32_t t159 = GM_LD(uint32_t, ((((uint8_t *)t158) + 80) + 4));
                gm_tl874t2atnlh3 t160;
                GM_ST(uint32_t, ((uint8_t *)&t160 + 0), t156);
                GM_ST(uint32_t, ((uint8_t *)&t160 + 4), t157);
                GM_ST(uint32_t, ((uint8_t *)&t160 + 8), t159);
                gm_b16_8 t161;
                GM_ST(void *, (uint8_t *)&t161, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t161 + 8, (uintptr_t)(0));
                gm_b0_1 t162 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t154, t155, t160, t161);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    void * t163 = gm_l0;
                    void * t164 = GM_LD(void *, ((uint8_t *)t163));
                    gm_b0_1 t165 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t164, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l16)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t166 = gm_l4;
                F.ret = t166;
                goto gm_fret;
            }
gm_lb16:;
            gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 289, 5);
        }
gm_lb3:;
    }
    {
        void * t167 = gm_l3;
        gm_t88rcucg1b7uk t168 = gm_l8;
        gm_f_kind_jcnt4hm((void *)&gm_l25, t167, GM_CONV(gm_csguankko4lmhd, t168));
        {
            {
                uint8_t t169 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                uint8_t t170 = (uint8_t)(t169 == ((uint8_t)13ULL));
                if (!t170) {
                    goto gm_lb18;
                }
                gm_l24 = ((uint8_t)1);
                goto gm_lb17;
            }
gm_lb18:;
            {
                uint8_t t171 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                uint8_t t172 = (uint8_t)(t171 == ((uint8_t)14ULL));
                if (!t172) {
                    goto gm_lb19;
                }
                gm_l24 = ((uint8_t)1);
                goto gm_lb17;
            }
gm_lb19:;
            {
                gm_l24 = ((uint8_t)0);
                goto gm_lb17;
            }
gm_lb20:;
            gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 313, 8);
        }
gm_lb17:;
        uint8_t t173 = gm_l24;
        if (t173) {
            void * t174 = gm_l0;
            gm_tl874t2atnlh3 t175 = gm_l2;
            gm_b16_8 t176;
            GM_ST(void *, (uint8_t *)&t176, (void *)(gm_s23siujajsn8e));
            GM_ST(uintptr_t, (uint8_t *)&t176 + 8, (uintptr_t)(110));
            gm_b0_1 t177 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t174, t175, t176);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            {
                {
                    void * t178 = gm_l0;
                    void * t179 = GM_LD(void *, ((uint8_t *)t178));
                    uint8_t t180 = GM_LD(uint8_t, (((uint8_t *)t179) + 672));
                    if (!t180) {
                        goto gm_lb22;
                    }
                    uint32_t t181 = gm_l7;
                    uint64_t t182 = (uint64_t)t181;
                    void * t183 = gm_l0;
                    uint64_t t184 = GM_LD(uint64_t, ((((uint8_t *)t183) + 672) + 8));
                    uint8_t t185 = ((t182 == t184));
                    if (!t185) {
                        goto gm_lb22;
                    }
                    {
                        gm_tl874t2atnlh3 t186 = gm_l2;
                        gm_b16_8 t187;
                        GM_ST(void *, (uint8_t *)&t187, (void *)(gm_slv0rdrsocvrt));
                        GM_ST(uintptr_t, (uint8_t *)&t187 + 8, (uintptr_t)(110));
                        gm_t4gut2c9fj1kt t188;
                        gm_f_error_s6hn871((void *)&t188, (void *)NULL, cx, NULL, t186, t187);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l17 = t188;
                    }
                    {
                        void * t189 = gm_l3;
                        gm_t88rcucg1b7uk t190 = gm_l5;
                        gm_f_kind_jcnt4hm((void *)&gm_l27, t189, GM_CONV(gm_csguankko4lmhd, t190));
                    }
                    {
                        {
                            uint8_t t191 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 0));
                            uint8_t t192 = (uint8_t)(t191 == ((uint8_t)14ULL));
                            if (!t192) {
                                goto gm_lb24;
                            }
                            gm_l26 = ((uint8_t)1);
                            goto gm_lb23;
                        }
gm_lb24:;
                        {
                            gm_l26 = ((uint8_t)0);
                            goto gm_lb23;
                        }
gm_lb25:;
                        gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 318, 12);
                    }
gm_lb23:;
                    uint8_t t193 = gm_l26;
                    if (t193) {
                        {
                            gm_trqfvmjtt4sij t194;
                            gm_f_list_jekodor((void *)&t194, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l18 = t194;
                        }
                        {
                            void * t195 = (void *)((uint8_t *)&F.l18);
                            uint32_t t196 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                            uint32_t t197 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
                            void * t198 = gm_l1;
                            uint32_t t199 = GM_LD(uint32_t, ((((uint8_t *)t198) + 80) + 4));
                            gm_tl874t2atnlh3 t200;
                            GM_ST(uint32_t, ((uint8_t *)&t200 + 0), t196);
                            GM_ST(uint32_t, ((uint8_t *)&t200 + 4), t197);
                            GM_ST(uint32_t, ((uint8_t *)&t200 + 8), t199);
                            gm_b16_8 t201;
                            GM_ST(void *, (uint8_t *)&t201, (void *)(gm_sc30ktgbs45q0));
                            GM_ST(uintptr_t, (uint8_t *)&t201 + 8, (uintptr_t)(3));
                            gm_tbgd14esf0jvi t202;
                            GM_ST(uint32_t, (uint8_t *)&t202 + 12, 0);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t202 + 0), t200);
                            GM_ST(gm_b16_8, ((uint8_t *)&t202 + 16), t201);
                            gm_b0_1 t203 = gm_f_push_k96mobn((void *)NULL, cx, NULL, t195, &t202);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t204 = (void *)((uint8_t *)&F.l18);
                            uint32_t t205 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                            void * t206 = gm_l1;
                            uint32_t t207 = GM_LD(uint32_t, ((((uint8_t *)t206) + 80) + 8));
                            void * t208 = gm_l1;
                            uint32_t t209 = GM_LD(uint32_t, ((((uint8_t *)t208) + 80) + 8));
                            gm_tl874t2atnlh3 t210;
                            GM_ST(uint32_t, ((uint8_t *)&t210 + 0), t205);
                            GM_ST(uint32_t, ((uint8_t *)&t210 + 4), t207);
                            GM_ST(uint32_t, ((uint8_t *)&t210 + 8), t209);
                            gm_b16_8 t211;
                            GM_ST(void *, (uint8_t *)&t211, (void *)(gm_s1asl1e1tvb0k));
                            GM_ST(uintptr_t, (uint8_t *)&t211 + 8, (uintptr_t)(1));
                            gm_tbgd14esf0jvi t212;
                            GM_ST(uint32_t, (uint8_t *)&t212 + 12, 0);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t212 + 0), t210);
                            GM_ST(gm_b16_8, ((uint8_t *)&t212 + 16), t211);
                            gm_b0_1 t213 = gm_f_push_k96mobn((void *)NULL, cx, NULL, t204, &t212);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t214 = (void *)((uint8_t *)&F.l17);
                        gm_b16_8 t215;
                        GM_ST(void *, (uint8_t *)&t215, (void *)(gm_s21284p79u3jq));
                        GM_ST(uintptr_t, (uint8_t *)&t215 + 8, (uintptr_t)(13));
                        gm_b16_8 t216 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
                        gm_b16_8 t217 = GM_LD(gm_b16_8, ((uint8_t *)&t216));
                        gm_b0_1 t218 = gm_f_add_fix_edits_em0b48a((void *)NULL, cx, NULL, t214, t215, t217);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t219 = gm_l0;
                        void * t220 = GM_LD(void *, ((uint8_t *)t219));
                        gm_b0_1 t221 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t220, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l17)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb21;
                }
gm_lb22:;
                void * t222 = gm_l0;
                gm_tl874t2atnlh3 t223 = gm_l2;
                void * t224 = gm_l0;
                gm_t88rcucg1b7uk t225 = gm_l8;
                gm_b16_8 t226 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t224, t225);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t227;
                GM_ST(gm_b16_8, ((uint8_t *)&t227 + 0), t226);
                gm_b16_8 t228 = gm_f_format_9811271((void *)NULL, cx, NULL, t227);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t229 = GM_LD(gm_b16_8, ((uint8_t *)&t228));
                gm_b0_1 t230 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t222, t223, t229);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb21:;
        }
    }
    {
        void * t231 = gm_l0;
        void * t232 = GM_LD(void *, ((uint8_t *)t231));
        gm_tl874t2atnlh3 t233 = gm_l2;
        void * t234 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t232, t233);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t234;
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
__attribute__((aligned(4))) void * gm_f_unwrap_ovlpn3r(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_unwrap_ovlpn3r F;
    void * gm_l0; /* cx */
    void * gm_l1; /* inner */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* v */
    gm_t88rcucg1b7uk gm_l4; /* t */
    uint8_t gm_l5; /* sigil */
    uint8_t gm_l6; /* wrong */
    gm_b16_8 gm_l7; /* right */
    gm_t88rcucg1b7uk gm_l9; /* ok */
    gm_t88rcucg1b7uk gm_l10; /* x */
    GM_STACK_CHECK(&F, 1791u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t53at80pfdus3 gm_l12;
    gm_b16_8 gm_l13;
    gm_b16_8 gm_l14;
    void * gm_l15;
    gm_t53at80pfdus3 gm_l16;
    void * t13 = gm_l0;
    void * t14 = gm_l1;
    gm_tkn42u7na3t81 t15;
    memset(&t15, 0, sizeof t15);
    void * t16 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t13, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t16;
    void * t17 = gm_l0;
    void * t18 = (void *)(((uint8_t *)t17) + 96);
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    void * t21 = gm_l3;
    gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t21));
    gm_t88rcucg1b7uk t23 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t18, t20, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t23;
    {
        {
            void * t24 = gm_l0;
            gm_tl874t2atnlh3 t25 = gm_l2;
            uint8_t t26 = gm_f_revised_2tejg5u(t24, GM_CONV(gm_cseahvg8v7p0vs, t25));
            if (!t26) {
                goto gm_lb2;
            }
            uint32_t t27 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
            uint32_t t28 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
            uint8_t t29 = (t27 > t28);
            if (!t29) {
                goto gm_lb2;
            }
            void * t30 = gm_l0;
            void * t31 = GM_LD(void *, ((uint8_t *)t30));
            void * t32 = GM_LD(void *, ((uint8_t *)t31));
            void * t33 = GM_LD(void *, ((uint8_t *)t32));
            uint32_t t34 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            void * t35 = gm_f_file_o15fqku(t33, t34);
            void * t36 = GM_LD(void *, (((uint8_t *)t35) + 16));
            uint64_t t37 = GM_LD(uint64_t, ((((uint8_t *)t35) + 16) + 8));
            uint32_t t38 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
            uint32_t r39; bool o40 = __builtin_sub_overflow(t38, ((uint32_t)1ULL), &r39);
            if (o40) gm_trap("integer overflow in `-`", gm_src2955num0q9tm, 65, 49);
            uint32_t t41 = r39;
            if ((uintptr_t)t41 >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)t41, t37, gm_src2955num0q9tm, 65, 18);
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)t36) + (uintptr_t)t41 * 1));
            gm_l5 = t42;
            void * t43 = gm_l0;
            void * t44 = GM_LD(void *, ((uint8_t *)t43));
            void * t45 = (void *)(((uint8_t *)t44) + 8);
            gm_t88rcucg1b7uk t46 = gm_l4;
            gm_f_kind_jcnt4hm((void *)&gm_l12, t45, GM_CONV(gm_csguankko4lmhd, t46));
            {
                {
                    uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                    uint8_t t48 = (uint8_t)(t47 == ((uint8_t)13ULL));
                    if (!t48) {
                        goto gm_lb4;
                    }
                    uint8_t t49 = gm_l5;
                    uint8_t t50 = ((t49 == ((uint8_t)33ULL)));
                    gm_l6 = t50;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                    uint8_t t52 = (uint8_t)(t51 == ((uint8_t)14ULL));
                    if (!t52) {
                        goto gm_lb5;
                    }
                    uint8_t t53 = gm_l5;
                    uint8_t t54 = ((t53 == ((uint8_t)63ULL)));
                    gm_l6 = t54;
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    gm_l6 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 66, 18);
            }
gm_lb3:;
            uint8_t t55 = gm_l6;
            if (t55) {
                uint8_t t56 = gm_l5;
                uint8_t t57 = ((t56 == ((uint8_t)33ULL)));
                if (t57) {
                    gm_b16_8 t58;
                    GM_ST(void *, (uint8_t *)&t58, (void *)(gm_sfqk3rro4g7t0));
                    GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(1));
                    gm_l7 = t58;
                } else {
                    gm_b16_8 t59;
                    GM_ST(void *, (uint8_t *)&t59, (void *)(gm_sf9a2kg3eo1gs));
                    GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(1));
                    gm_l7 = t59;
                }
                {
                    gm_tl874t2atnlh3 t60 = gm_l2;
                    uint8_t t61 = gm_l5;
                    uint8_t t62 = ((t61 == ((uint8_t)33ULL)));
                    if (t62) {
                        gm_b16_8 t63;
                        GM_ST(void *, (uint8_t *)&t63, (void *)(gm_sf9a2kg3eo1gs));
                        GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(1));
                        gm_l13 = t63;
                    } else {
                        gm_b16_8 t64;
                        GM_ST(void *, (uint8_t *)&t64, (void *)(gm_sfqk3rro4g7t0));
                        GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(1));
                        gm_l13 = t64;
                    }
                    gm_b16_8 t65 = gm_l13;
                    uint8_t t66 = gm_l5;
                    uint8_t t67 = ((t66 == ((uint8_t)33ULL)));
                    if (t67) {
                        gm_b16_8 t68;
                        GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sheqjgm1fdup9));
                        GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(8));
                        gm_l14 = t68;
                    } else {
                        gm_b16_8 t69;
                        GM_ST(void *, (uint8_t *)&t69, (void *)(gm_spvoahqrh061c));
                        GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(11));
                        gm_l14 = t69;
                    }
                    gm_b16_8 t70 = gm_l14;
                    void * t71 = gm_l0;
                    gm_t88rcucg1b7uk t72 = gm_l4;
                    gm_b16_8 t73 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t71, t72);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t74 = gm_l7;
                    gm_t0uuhaljsf410 t75;
                    GM_ST(gm_b16_8, ((uint8_t *)&t75 + 0), t65);
                    GM_ST(gm_b16_8, ((uint8_t *)&t75 + 16), t70);
                    GM_ST(gm_b16_8, ((uint8_t *)&t75 + 32), t73);
                    GM_ST(gm_b16_8, ((uint8_t *)&t75 + 48), t74);
                    gm_b16_8 t76 = gm_f_format_6lpj98r((void *)NULL, cx, NULL, &t75);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&t76));
                    gm_t4gut2c9fj1kt t78;
                    gm_f_error_s6hn871((void *)&t78, (void *)NULL, cx, NULL, t60, t77);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l8 = t78;
                }
                void * t79 = (void *)((uint8_t *)&F.l8);
                gm_b16_8 t80 = gm_l7;
                gm_tnpifv20irnph t81;
                GM_ST(gm_b16_8, ((uint8_t *)&t81 + 0), t80);
                gm_b16_8 t82 = gm_f_format_ooibcq2((void *)NULL, cx, NULL, t81);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&t82));
                uint32_t t84 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                uint32_t t85 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
                uint32_t r86; bool o87 = __builtin_sub_overflow(t85, ((uint32_t)1ULL), &r86);
                if (o87) gm_trap("integer overflow in `-`", gm_src2955num0q9tm, 74, 89);
                uint32_t t88 = r86;
                uint32_t t89 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
                gm_tl874t2atnlh3 t90;
                GM_ST(uint32_t, ((uint8_t *)&t90 + 0), t84);
                GM_ST(uint32_t, ((uint8_t *)&t90 + 4), t88);
                GM_ST(uint32_t, ((uint8_t *)&t90 + 8), t89);
                gm_b16_8 t91 = gm_l7;
                gm_b0_1 t92 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t79, t83, t90, t91);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    void * t93 = gm_l0;
                    void * t94 = GM_LD(void *, ((uint8_t *)t93));
                    gm_b0_1 t95 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t94, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t96 = gm_l0;
    void * t97 = GM_LD(void *, ((uint8_t *)t96));
    void * t98 = (void *)(((uint8_t *)t97) + 8);
    gm_t88rcucg1b7uk t99 = gm_l4;
    gm_f_kind_jcnt4hm((void *)&gm_l16, t98, GM_CONV(gm_csguankko4lmhd, t99));
    {
        {
            uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
            uint8_t t101 = (uint8_t)(t100 == ((uint8_t)14ULL));
            if (!t101) {
                goto gm_lb8;
            }
            gm_t88rcucg1b7uk t102 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l16) + 8) + 4));
            gm_l9 = t102;
            gm_t88rcucg1b7uk t103 = gm_l9;
            void * t104 = gm_l3;
            gm_tsplfr33dsvji t105;
            GM_ST(uint8_t, (uint8_t *)&t105 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t105 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t105 + 12, 0);
            GM_ST(void *, ((uint8_t *)&t105 + 0), t104);
            GM_ST(uint8_t, ((uint8_t *)&t105 + 8), ((uint8_t)1));
            gm_tl874t2atnlh3 t106 = gm_l2;
            gm_tmun1frmr8p8u t107;
            memset(&t107, 0, sizeof t107);
            GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)39ULL));
            GM_ST(gm_tsplfr33dsvji, ((uint8_t *)&t107 + 8), t105);
            void * t108 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t103, &t107, t106);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t108;
            goto gm_fret;
        }
gm_lb8:;
        {
            uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
            uint8_t t110 = (uint8_t)(t109 == ((uint8_t)13ULL));
            if (!t110) {
                goto gm_lb9;
            }
            gm_t88rcucg1b7uk t111 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l16) + 8));
            gm_l10 = t111;
            uint32_t t112 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
            uint32_t t113 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
            uint8_t t114 = (t112 > t113);
            if (t114) {
                void * t115 = gm_l0;
                uint32_t t116 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                uint32_t t117 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
                uint32_t r118; bool o119 = __builtin_sub_overflow(t117, ((uint32_t)1ULL), &r118);
                if (o119) gm_trap("integer overflow in `-`", gm_src2955num0q9tm, 81, 80);
                uint32_t t120 = r118;
                uint32_t t121 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
                gm_tl874t2atnlh3 t122;
                GM_ST(uint32_t, ((uint8_t *)&t122 + 0), t116);
                GM_ST(uint32_t, ((uint8_t *)&t122 + 4), t120);
                GM_ST(uint32_t, ((uint8_t *)&t122 + 8), t121);
                gm_b16_8 t123;
                GM_ST(void *, (uint8_t *)&t123, (void *)(gm_sfqk3rro4g7t0));
                GM_ST(uintptr_t, (uint8_t *)&t123 + 8, (uintptr_t)(1));
                gm_b0_1 t124 = gm_f_migrate_l0jtj2l((void *)NULL, cx, NULL, t115, t122, t123);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_t88rcucg1b7uk t125 = gm_l10;
            void * t126 = gm_l3;
            gm_tsplfr33dsvji t127;
            GM_ST(uint8_t, (uint8_t *)&t127 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t127 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t127 + 12, 0);
            GM_ST(void *, ((uint8_t *)&t127 + 0), t126);
            GM_ST(uint8_t, ((uint8_t *)&t127 + 8), ((uint8_t)0));
            gm_tl874t2atnlh3 t128 = gm_l2;
            gm_tmun1frmr8p8u t129;
            memset(&t129, 0, sizeof t129);
            GM_ST(uint8_t, ((uint8_t *)&t129 + 0), ((uint8_t)39ULL));
            GM_ST(gm_tsplfr33dsvji, ((uint8_t *)&t129 + 8), t127);
            void * t130 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t125, &t129, t128);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t130;
            goto gm_fret;
        }
gm_lb9:;
        {
            uint8_t t131 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
            uint8_t t132 = (uint8_t)(t131 == ((uint8_t)26ULL));
            if (!t132) {
                goto gm_lb10;
            }
            void * t133 = gm_l0;
            void * t134 = GM_LD(void *, ((uint8_t *)t133));
            gm_tl874t2atnlh3 t135 = gm_l2;
            void * t136 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t134, t135);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t136;
            goto gm_fret;
        }
gm_lb10:;
        {
            {
                gm_tl874t2atnlh3 t137 = gm_l2;
                void * t138 = gm_l0;
                gm_t88rcucg1b7uk t139 = gm_l4;
                gm_b16_8 t140 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t138, t139);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t141;
                GM_ST(gm_b16_8, ((uint8_t *)&t141 + 0), t140);
                gm_b16_8 t142 = gm_f_format_r9ucmbl((void *)NULL, cx, NULL, t141);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t143 = GM_LD(gm_b16_8, ((uint8_t *)&t142));
                gm_t4gut2c9fj1kt t144;
                gm_f_error_s6hn871((void *)&t144, (void *)NULL, cx, NULL, t137, t143);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l11 = t144;
            }
            void * t145 = (void *)((uint8_t *)&F.l11);
            gm_b16_8 t146;
            GM_ST(void *, (uint8_t *)&t146, (void *)(gm_sd595do4sjvna));
            GM_ST(uintptr_t, (uint8_t *)&t146 + 8, (uintptr_t)(10));
            uint32_t t147 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            void * t148 = gm_l1;
            uint32_t t149 = GM_LD(uint32_t, ((((uint8_t *)t148) + 80) + 8));
            uint32_t t150 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
            gm_tl874t2atnlh3 t151;
            GM_ST(uint32_t, ((uint8_t *)&t151 + 0), t147);
            GM_ST(uint32_t, ((uint8_t *)&t151 + 4), t149);
            GM_ST(uint32_t, ((uint8_t *)&t151 + 8), t150);
            gm_b16_8 t152;
            GM_ST(void *, (uint8_t *)&t152, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(0));
            gm_b0_1 t153 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t145, t146, t151, t152);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t154 = gm_l0;
                void * t155 = GM_LD(void *, ((uint8_t *)t154));
                gm_b0_1 t156 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t155, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l11)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t157 = gm_l3;
            F.ret = t157;
            goto gm_fret;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_src2955num0q9tm, 78, 5);
    }
gm_lb7:;
    void * t158 = gm_l15;
    F.ret = t158;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
