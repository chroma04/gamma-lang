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
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct __attribute__((aligned(16))) { uint8_t a[16]; } gm_t9s1tiskrmg88;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct __attribute__((aligned(32))) { uint8_t a[32]; } gm_tloli3q8gou6k;
typedef struct { uint8_t f0; uint8_t p1[3]; union { int32_t v0; } f1; } gm_toe5fmr3vvf4d;
typedef struct { uint8_t a[832]; } gm_tsoqes8js6nm3;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
typedef int8_t gm_v32i8 __attribute__((vector_size(32)));
typedef uint8_t gm_v32u8 __attribute__((vector_size(32)));
typedef struct { uint64_t f0; uint8_t f1; uint8_t p2[7]; uint64_t f2; gm_b16_8 f3; gm_b16_8 f4; uint8_t f5; uint8_t f6; uint8_t pe[6]; } gm_t0rfe1ou14h21;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; int64_t f2; uint32_t f3; uint8_t pe[4]; } gm_t5j14m8ru132p;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { gm_b16_8 a[3]; } gm_t9bmh80edou9c;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_t9s1tiskrmg88) == 16 && _Alignof(gm_t9s1tiskrmg88) == 16 && offsetof(gm_t9s1tiskrmg88, a) == 0, "layout of `#simd [16]u8`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { gm_b16_8 a[7]; } gm_tdv3dkjvo1l7t;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; gm_b16_8 f2; gm_b16_8 f3; } gm_tipro5npl6rd8;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; } f1; } gm_tl572d7579hns;
_Static_assert(sizeof(gm_tloli3q8gou6k) == 32 && _Alignof(gm_tloli3q8gou6k) == 32 && offsetof(gm_tloli3q8gou6k, a) == 0, "layout of `#simd [32]u8`");
_Static_assert(sizeof(gm_toe5fmr3vvf4d) == 8 && _Alignof(gm_toe5fmr3vvf4d) == 4 && offsetof(gm_toe5fmr3vvf4d, f0) == 0 && offsetof(gm_toe5fmr3vvf4d, f1) == 4, "layout of `IoError`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_tsoqes8js6nm3) == 832 && _Alignof(gm_tsoqes8js6nm3) == 1 && offsetof(gm_tsoqes8js6nm3, a) == 0, "layout of `[832]u8`");
_Static_assert(sizeof(gm_t0rfe1ou14h21) == 64 && _Alignof(gm_t0rfe1ou14h21) == 8 && offsetof(gm_t0rfe1ou14h21, f0) == 0 && offsetof(gm_t0rfe1ou14h21, f1) == 8 && offsetof(gm_t0rfe1ou14h21, f2) == 16 && offsetof(gm_t0rfe1ou14h21, f3) == 24 && offsetof(gm_t0rfe1ou14h21, f4) == 40 && offsetof(gm_t0rfe1ou14h21, f5) == 56 && offsetof(gm_t0rfe1ou14h21, f6) == 57, "layout of `Target`");
_Static_assert(sizeof(gm_t5j14m8ru132p) == 32 && _Alignof(gm_t5j14m8ru132p) == 8 && offsetof(gm_t5j14m8ru132p, f0) == 0 && offsetof(gm_t5j14m8ru132p, f1) == 8 && offsetof(gm_t5j14m8ru132p, f2) == 16 && offsetof(gm_t5j14m8ru132p, f3) == 24, "layout of `FileInfo`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t9bmh80edou9c) == 48 && _Alignof(gm_t9bmh80edou9c) == 8 && offsetof(gm_t9bmh80edou9c, a) == 0, "layout of `[3]string`");
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tdv3dkjvo1l7t) == 112 && _Alignof(gm_tdv3dkjvo1l7t) == 8 && offsetof(gm_tdv3dkjvo1l7t, a) == 0, "layout of `[7]string`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_t5j14m8ru132p v1; } f1; } gm_tih6h4avv5nrb;
_Static_assert(sizeof(gm_tipro5npl6rd8) == 40 && _Alignof(gm_tipro5npl6rd8) == 8 && offsetof(gm_tipro5npl6rd8, f0) == 0 && offsetof(gm_tipro5npl6rd8, f1) == 4 && offsetof(gm_tipro5npl6rd8, f2) == 8 && offsetof(gm_tipro5npl6rd8, f3) == 24, "layout of `Ran`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_th2lqbo77pvsc f2; } gm_tji6flc1b40vj;
_Static_assert(sizeof(gm_tl572d7579hns) == 24 && _Alignof(gm_tl572d7579hns) == 8 && offsetof(gm_tl572d7579hns, f0) == 0 && offsetof(gm_tl572d7579hns, f1) == 8, "layout of `string!()`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_t6j6smj7qoctu f0; uint8_t f1; uint8_t pe[7]; } gm_ttu09lij36f8c;
_Static_assert(sizeof(gm_tih6h4avv5nrb) == 40 && _Alignof(gm_tih6h4avv5nrb) == 8 && offsetof(gm_tih6h4avv5nrb, f0) == 0 && offsetof(gm_tih6h4avv5nrb, f1) == 8, "layout of `IoError!FileInfo`");
_Static_assert(sizeof(gm_tji6flc1b40vj) == 56 && _Alignof(gm_tji6flc1b40vj) == 8 && offsetof(gm_tji6flc1b40vj, f0) == 0 && offsetof(gm_tji6flc1b40vj, f1) == 16 && offsetof(gm_tji6flc1b40vj, f2) == 32, "layout of `TreeEntry`");
_Static_assert(sizeof(gm_ttu09lij36f8c) == 40 && _Alignof(gm_ttu09lij36f8c) == 8 && offsetof(gm_ttu09lij36f8c, f0) == 0 && offsetof(gm_ttu09lij36f8c, f1) == 32, "layout of `?Split`");
struct gm_fr_check_link_chains_sttldqn {
    gm_frame h;
    gm_tji6flc1b40vj l3; /* e */
    gm_trqfvmjtt4sij l5; /* dir */
    gm_tl572d7579hns ret;
    gm_b0_1 w1;
};
struct gm_fr_check_link_glakqpq {
    gm_frame h;
    uint64_t l3; /* depth */
    gm_tl572d7579hns ret;
    gm_b0_1 w0;
};
struct gm_fr_check_triple_uqaropr {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* parts */
    gm_t0rfe1ou14h21 l9; /* tg */
    gm_tl572d7579hns ret;
    gm_b0_1 w0;
};
struct gm_fr_contains_gkki4kq {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_copy_from_f7j6p05 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_count_9fkti0l {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_decimal_bits_c63p8nv {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_eq_ignore_case_qqsqlkn {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fields_ojgi3et {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_find_byte_311tun2 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_ignore_case_bt2enjl {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_nab29co {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_for_body_1avb45k {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_1vrv15m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_25s43ua {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_5dbk4lt {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_621o1go {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_e61ld42 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_ekh6vri {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* parts */
    gm_b0_1 ret;
    gm_b0_1 w0;
};
struct gm_fr_for_body_g303nmp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_h2goq9u {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_hb9k0f9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_hp43uj8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_i2koblr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_i57ffpm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_jvjn1fs {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* parts */
    gm_b0_1 ret;
    gm_b0_1 w0;
};
struct gm_fr_for_body_madjcvh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_n4d1tmm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_v9rrumf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_is_file_tcuv9rv {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_space_uen38t5 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_upper_iekrftp {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_join_sfknljb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_leaves_directory_kq5llq4 {
    gm_frame h;
    uint8_t ret;
    gm_b0_1 w0;
};
struct gm_fr_left_shift_77i68r4 {
    gm_frame h;
    gm_tsoqes8js6nm3 l2; /* scratch */
    gm_b0_1 ret;
};
struct gm_fr_lines_9uns0k2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_matches_at_jjpfr5u {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_path_less_il538gm {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* x */
    gm_trqfvmjtt4sij l4; /* y */
    uint8_t ret;
    gm_b0_1 w0;
    gm_b0_1 w1;
};
struct gm_fr_program_on_path_fm43kjf {
    gm_frame h;
    gm_b16_8 l0; /* prog */
    uint8_t ret;
    gm_b0_1 w0;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_replace_alloc_t7hndlq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_replace_lf6hcmn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_rfind_ai5s2js {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_right_shift_22mtui8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_rounded_integer_f0bb6k4 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_shift_3amrqim {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_should_round_up_s6nkn8b {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_split_any_6nsc54n {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_split_obtinjv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_split_once_mqcu1ce {
    gm_frame h;
    gm_ttu09lij36f8c ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_strip_prefix_b4949s8 {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_strip_suffix_8155gbi {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_terms_gfuh3dq {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* words */
    gm_trqfvmjtt4sij l3; /* content */
    gm_trqfvmjtt4sij l8; /* out */
    gm_b16_8 l12; /* w */
    gm_trqfvmjtt4sij l13; /* alts */
    uint8_t l17; /* in_group */
    gm_trqfvmjtt4sij ret;
    gm_b0_1 w0;
    gm_b0_1 w4;
    gm_b0_1 w5;
};
struct gm_fr_to_lower_0fu6efk {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_trim_decimal_56e5p3i {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_trim_end_6sjv6rg {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_trim_fdrfe6i {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_trim_start_179crak {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_unpack_into_kqij1d2 {
    gm_frame h;
    gm_t9bmh80edou9c l6; /* names_args */
    gm_tipro5npl6rd8 l7; /* names_run */
    gm_t9bmh80edou9c l8; /* types_args */
    gm_tipro5npl6rd8 l9; /* types_run */
    gm_trqfvmjtt4sij l10; /* names */
    gm_trqfvmjtt4sij l12; /* types */
    gm_tdv3dkjvo1l7t l21; /* args */
    gm_tipro5npl6rd8 l22; /* r */
    gm_tl572d7579hns ret;
    gm_b0_1 w0;
    gm_b0_1 w1;
};
struct gm_fr_words_eeicdvm {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_trqfvmjtt4sij ret;
    gm_b0_1 w0;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) uint8_t gm_f_contains_gkki4kq(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_copy_from_f7j6p05(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint64_t gm_f_count_9fkti0l(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint64_t gm_f_decimal_bits_c63p8nv(void * a0, uint32_t a1, uint32_t a2, int64_t a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
__attribute__((aligned(4))) uint8_t gm_f_ends_with_biriu5l(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_eq_ignore_case_qqsqlkn(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fields_ojgi3et(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fields_ojgi3et_sfcmm6t(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fields_ojgi3et_sn0ag7h(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fields_ojgi3et_sq5308c(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fields_ojgi3et_sroqsp4(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_byte_311tun2(gm_b16_8 a0, uint8_t a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_ignore_case_bt2enjl(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_nab29co(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_0i5hnkq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_1063u09(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_1avb45k(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_1vrv15m(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_25s43ua(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_2r0tfpa(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_3400t3p(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_5dbk4lt(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_5dma72c(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_621o1go(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_6ji90d8(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_8jjs01b(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_9un13vc(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_cbj68cn(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_e61ld42(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_ekh6vri(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_fe8qj55(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_g303nmp(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_g88hj6k(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_g9kn84c(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_h2goq9u(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_hb9k0f9(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_hp43uj8(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_i2koblr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_i57ffpm(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_ig27ig2(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_jvjn1fs(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_k71nruu(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_keqa9hq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_kocuepv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_kt2btqp(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_m3jv2f1(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_m8t719h(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_madjcvh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_n4d1tmm(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_sgr2r09(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_t2jmto9(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_tdd1e60(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_udhhmq1(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_ui39jfe(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_upl7eqb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_v9rrumf(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_vetgq3s(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_vgf3305(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_vgkso8j(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_hdeg351(gm_b16_8 a0, uint8_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_file_tcuv9rv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_space_uen38t5(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_upper_iekrftp(uint8_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_qveh5b2(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_left_shift_77i68r4(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_s025qou(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_s0g5ifv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_s1a2ss9(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_s2j464v(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_s30klli(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_s6c8nso(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_s8gann4(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sa157kc(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sbt66tu(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sersjf1(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sfohpq4(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_shc1gfd(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sjed3ce(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_skf9uq5(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sn8tum4(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_snhh6ss(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sqdm19s(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sssrp43(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sui70hp(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_lowered_hjd29r4(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_2ip78bj(void *env, gm_node *cx, gm_node *inst, uint64_t a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_matches_at_jjpfr5u(gm_b16_8 a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_replace_alloc_t7hndlq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_replace_lf6hcmn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_rfind_ai5s2js(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_right_shift_22mtui8(void * a0, uint32_t a1);
__attribute__((aligned(4))) uint64_t gm_f_rounded_integer_f0bb6k4(void * a0);
__attribute__((aligned(4))) void gm_f_shift_3amrqim(void * a0, int64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_should_round_up_s6nkn8b(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_any_6nsc54n(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_any_6nsc54n_se8fs4l(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s0tmdhh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s0v7938(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s1om374(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s44sj5s(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s5hgl7n(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s76o7tg(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s7d377q(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s7ptusf(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s82016o(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s8m2rsv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_sbt8562(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_shbdnkf(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_sq2k3vc(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_srbe6jg(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_st26gm6(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_st80pr1(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_stnipdi(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_sug6v1g(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_sumnih7(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_sut5g99(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_svmmoet(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_split_once_mqcu1ce(void *gm_out, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_ttu09lij36f8c gm_f_split_once_mqcu1ce_c(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_strip_prefix_b4949s8(void *gm_out, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_th2lqbo77pvsc gm_f_strip_prefix_b4949s8_c(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_strip_suffix_8155gbi(void *gm_out, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_th2lqbo77pvsc gm_f_strip_suffix_8155gbi_c(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_to_lower_0fu6efk(uint8_t a0);
__attribute__((aligned(4))) void gm_f_trim_decimal_56e5p3i(void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_end_6sjv6rg(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_fdrfe6i(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_start_179crak(gm_b16_8 a0);
GM_NOINLINE bool gm_pf1m4b8q4e78(gm_node *cx, const void *d, uintptr_t n, const char *file, uint32_t line, uint32_t col);
extern uint8_t gm_chv3533b78v[72] __attribute__((aligned(8)));
extern uint8_t gm_kncs61m5v5l[40] __attribute__((aligned(8)));
extern uint8_t gm_ktea0vhegjq[40] __attribute__((aligned(8)));
extern const uint8_t gm_s6hiq18oa7ku0[32];
extern const uint8_t gm_snenkhfev166s[3];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_som0q53jqvjh3[5];
extern const uint8_t gm_spgsforhruitc[30];
extern const uint8_t gm_sqofr58g480ri[39];
extern const char gm_src2ah81i3aa8hm[];
extern const char gm_src3d0v42kavhv7[];
extern const char gm_src3s76fqo1a9jk[];
extern const char gm_src4mnsbede6fos[];
extern const char gm_srcbq9k9kvdokbf[];
extern const char gm_srcc24pnihhgkug[];
extern const char gm_srcc2qutubarto1[];
extern const char gm_srcfsgd7am8l08o[];
extern const char gm_srcgr7vbgb5cqmg[];
extern const char gm_srchhdunc42909u[];
extern const char gm_srci5ni72s6oj5f[];
extern const char gm_srcmm27gepldtcm[];
extern const char gm_srcn623bb2dv5no[];
extern const char gm_srcrgc9bkquf6nr[];
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline __attribute__((aligned(4))) uint8_t gm_f_contains_gkki4kq(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_contains_gkki4kq F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* needle */
    GM_STACK_CHECK_SHALLOW(&F, 101u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    gm_tf5srh4mp4b3i gm_l3;
    gm_b16_8 t5 = gm_l0;
    gm_b16_8 t6 = gm_l1;
    gm_tf5srh4mp4b3i t7 = gm_f_find_nab29co(t5, t6);
    gm_l3 = t7;
    {
        {
            uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
            if (t8) {
                goto gm_lb2;
            }
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src3d0v42kavhv7, 128, 50);
    }
gm_lb1:;
    uint8_t t9 = gm_l2;
    F.ret = t9;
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
    uint64_t r7; bool o8 = __builtin_sub_overflow(t5, t6, &r7);
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 98, 8);
    uint64_t t9 = r7;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t11 = (t9 < t10);
    if (t11) {
        void * t12 = gm_l0;
        uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_b16_8 t14 = gm_l1;
        gm_b0_1 t15 = gm_f_regrow_3cp9o8d((void *)NULL, cx, NULL, t12, t13, t14);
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
        GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t17 + (uintptr_t)t18 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
        gm_b16_8 t26 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t25)), GM_LD(void *, ((uint8_t *)&t26)), GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) * 1);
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
    GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t29 + (uintptr_t)((uint64_t)0ULL) * 1)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_1avb45k(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_1avb45k F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 82u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            gm_b16_8 t5 = gm_l1;
            gm_b16_8 t6;
            GM_ST(void *, (uint8_t *)&t6, (void *)(gm_snenkhfev166s));
            GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(2));
            uint8_t t7 = (gm_eq0iqiubfm7e(((uint8_t *)&t5), ((uint8_t *)&t6)));
            if (t7) {
                uint8_t t8 = 0;
                ((struct gm_fr_leaves_directory_kq5llq4 *)((&F.h)->up))->ret = ((uint8_t)1);
                gm_unw.kind = GM_RETURN; gm_unw.frame = ((&F.h)->up); gm_unw.label = 0; gm_unw.is_err = t8;
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_src3s76fqo1a9jk, 131, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_1vrv15m(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_1vrv15m F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* c */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_path_less_il538gm *)((&F.h)->up))->l2);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 185, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_25s43ua(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_25s43ua F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* dir */
    GM_STACK_CHECK(&F, 98u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            gm_b16_8 t5 = gm_l1;
            gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_program_on_path_fm43kjf *)((&F.h)->up))->l0));
            gm_b16_8 t7 = gm_f_join_qveh5b2((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t8 = gm_f_is_file_tcuv9rv((void *)NULL, cx, NULL, t7);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (t8) {
                uint8_t t9 = 0;
                ((struct gm_fr_program_on_path_fm43kjf *)((&F.h)->up))->ret = ((uint8_t)1);
                gm_unw.kind = GM_RETURN; gm_unw.frame = ((&F.h)->up); gm_unw.label = 0; gm_unw.is_err = t9;
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srchhdunc42909u, 114, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_5dbk4lt(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_5dbk4lt F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* line */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            gm_b16_8 t5 = gm_l1;
            if (gm_pf1m4b8q4e78(cx, gm_som0q53jqvjh3, 4, gm_src4mnsbede6fos, 57, 36)) {
                goto gm_lad;
            }
            if ((GM_LD(uintptr_t, ((uint8_t *)&t5) + 8) != 0 && gm_pf1m4b8q4e78(cx, GM_LD(void *, ((uint8_t *)&t5)), GM_LD(uintptr_t, ((uint8_t *)&t5) + 8), gm_src4mnsbede6fos, 57, 36))) {
                goto gm_lad;
            }
            if (gm_pf1m4b8q4e78(cx, gm_so514oj5nbhcu, 1, gm_src4mnsbede6fos, 57, 36)) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_src4mnsbede6fos, 57, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_621o1go(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_621o1go F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* g */
    GM_STACK_CHECK_SHALLOW(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            gm_b16_8 t5 = gm_l1;
            gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_terms_gfuh3dq *)((&F.h)->up))->l12));
            uint8_t t7 = (gm_eq0iqiubfm7e(((uint8_t *)&t5), ((uint8_t *)&t6)));
            if (t7) {
                GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_terms_gfuh3dq *)((&F.h)->up))->l17), ((uint8_t)1));
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 96, 13);
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_e61ld42(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_e61ld42 F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* w */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_words_eeicdvm *)((&F.h)->up))->l1);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcn623bb2dv5no, 314, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_g303nmp(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_g303nmp F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* c */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_check_link_chains_sttldqn *)((&F.h)->up))->l5);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 295, 9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_h2goq9u(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_h2goq9u F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* p */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_for_body_ekh6vri *)((&F.h)->up))->l2);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 173, 9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_hb9k0f9(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_hb9k0f9 F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* p */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_for_body_jvjn1fs *)((&F.h)->up))->l2);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 139, 9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_hp43uj8(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_hp43uj8 F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* line */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_unpack_into_kqij1d2 *)((&F.h)->up))->l10);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_src3s76fqo1a9jk, 102, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_i2koblr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_i2koblr F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* p */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_check_triple_uqaropr *)((&F.h)->up))->l2);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcmm27gepldtcm, 272, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_i57ffpm(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_i57ffpm F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* c */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_path_less_il538gm *)((&F.h)->up))->l4);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 187, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_madjcvh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_madjcvh F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* g */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            gm_b16_8 t5 = gm_l1;
            gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_terms_gfuh3dq *)((&F.h)->up))->l12));
            uint8_t t7 = (!gm_eq0iqiubfm7e(((uint8_t *)&t5), ((uint8_t *)&t6)));
            if (t7) {
                void * t8 = (void *)((uint8_t *)&((struct gm_fr_terms_gfuh3dq *)((&F.h)->up))->l13);
                gm_b16_8 t9 = gm_l1;
                gm_b0_1 t10 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t8, t9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 100, 17);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_n4d1tmm(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_n4d1tmm F;
    gm_b16_8 gm_l0; /* <item> */
    GM_STACK_CHECK_SHALLOW(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_check_link_glakqpq *)((&F.h)->up))->l3));
            uint64_t r5; bool o6 = __builtin_add_overflow(t4, ((uint64_t)1ULL), &r5);
            if (o6) gm_trap("integer overflow in `+`", gm_srcbq9k9kvdokbf, 274, 36);
            uint64_t t7 = r5;
            GM_ST(uint64_t, ((uint8_t *)&((struct gm_fr_check_link_glakqpq *)((&F.h)->up))->l3), t7);
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 274, 5);
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_v9rrumf(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_v9rrumf F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* w */
    GM_STACK_CHECK(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t6 = (t5 > ((uint64_t)0ULL));
            if (t6) {
                void * t7 = (void *)((uint8_t *)&((struct gm_fr_terms_gfuh3dq *)((&F.h)->up))->l1);
                gm_b16_8 t8 = gm_l1;
                gm_b16_8 t9 = gm_f_lowered_hjd29r4((void *)NULL, cx, NULL, t8);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t10 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t7, t9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 80, 5);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_space_uen38t5(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_space_uen38t5 F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 25u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t gm_l2;
    uint8_t gm_l3;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t t2 = gm_l0;
    uint8_t t3 = ((t2 == ((uint8_t)32ULL)));
    if (t3) {
        gm_l5 = ((uint8_t)1);
    } else {
        uint8_t t4 = gm_l0;
        uint8_t t5 = ((t4 == ((uint8_t)9ULL)));
        gm_l5 = t5;
    }
    uint8_t t6 = gm_l5;
    if (t6) {
        gm_l4 = ((uint8_t)1);
    } else {
        uint8_t t7 = gm_l0;
        uint8_t t8 = ((t7 == ((uint8_t)10ULL)));
        gm_l4 = t8;
    }
    uint8_t t9 = gm_l4;
    if (t9) {
        gm_l3 = ((uint8_t)1);
    } else {
        uint8_t t10 = gm_l0;
        uint8_t t11 = ((t10 == ((uint8_t)13ULL)));
        gm_l3 = t11;
    }
    uint8_t t12 = gm_l3;
    if (t12) {
        gm_l2 = ((uint8_t)1);
    } else {
        uint8_t t13 = gm_l0;
        uint8_t t14 = ((t13 == ((uint8_t)11ULL)));
        gm_l2 = t14;
    }
    uint8_t t15 = gm_l2;
    if (t15) {
        gm_l1 = ((uint8_t)1);
    } else {
        uint8_t t16 = gm_l0;
        uint8_t t17 = ((t16 == ((uint8_t)12ULL)));
        gm_l1 = t17;
    }
    uint8_t t18 = gm_l1;
    F.ret = t18;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_upper_iekrftp(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_upper_iekrftp F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((uint8_t)65ULL));
    if (t3) {
        uint8_t t4 = gm_l0;
        uint8_t t5 = (t4 <= ((uint8_t)90ULL));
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
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_starts_with_6vvt01e F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 116u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t4 = (t2 > t3);
    if (t4) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t5 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t8 = ((uintptr_t)t7) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    gm_b16_8 t10 = gm_l1;
    uint8_t t11 = (gm_eq0iqiubfm7e(((uint8_t *)&t9), ((uint8_t *)&t10)));
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_to_lower_0fu6efk(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_lower_0fu6efk F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 10u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = gm_f_is_upper_iekrftp(t2);
    if (t3) {
        uint8_t t4 = gm_l0;
        uint8_t r5; bool o6 = __builtin_add_overflow(t4, ((uint8_t)32ULL), &r5);
        if (o6) gm_trap("integer overflow in `+`", gm_srci5ni72s6oj5f, 52, 53);
        uint8_t t7 = r5;
        gm_l1 = t7;
    } else {
        uint8_t t8 = gm_l0;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_fdrfe6i(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_trim_fdrfe6i F;
    gm_b16_8 gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_f_trim_start_179crak(t2);
    gm_b16_8 t4 = gm_f_trim_end_6sjv6rg(t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint8_t gm_f_contains_gkki4kq(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint64_t gm_f_count_9fkti0l(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_count_9fkti0l F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* needle */
    uint64_t gm_l2; /* n */
    gm_b16_8 gm_l3; /* rest */
    uint64_t gm_l4; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 306u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l5;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t6 = ((t5 == ((uint64_t)0ULL)));
    if (t6) {
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(gm_spgsforhruitc));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(29));
        gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t7)), GM_LD(uintptr_t, ((uint8_t *)&t7) + 8), gm_src3d0v42kavhv7, 146, 26);
    }
    gm_l2 = ((uint64_t)0ULL);
    gm_b16_8 t8 = gm_l0;
    gm_l3 = t8;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                gm_b16_8 t9 = gm_l3;
                gm_b16_8 t10 = gm_l1;
                gm_tf5srh4mp4b3i t11 = gm_f_find_nab29co(t9, t10);
                gm_l5 = t11;
                uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
                if (t12) {
                    uint64_t t13 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
                    gm_l4 = t13;
                } else {
                    goto gm_lb1;
                }
                uint64_t t14 = gm_l2;
                uint64_t r15; bool o16 = __builtin_add_overflow(t14, ((uint64_t)1ULL), &r15);
                if (o16) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 151, 9);
                uint64_t t17 = r15;
                gm_l2 = t17;
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t20 = gm_l4;
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t r22; bool o23 = __builtin_add_overflow(t20, t21, &r22);
                if (o23) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 152, 21);
                uint64_t t24 = r22;
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t26 = (uintptr_t)t24;
                uint64_t t27 = (uintptr_t)t25;
                if (t26 > t27 || t27 > (uintptr_t)t19) gm_trap_slice(t26, t27, t19, gm_src3d0v42kavhv7, 152, 16);
                uint64_t t28 = ((uintptr_t)t25) - (uintptr_t)t24;
                gm_b16_8 t29;
                GM_ST(void *, (uint8_t *)&t29, (void *)(((uint8_t *)t18 + (uintptr_t)t24 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(t28));
                gm_l3 = t29;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t30 = gm_l2;
    F.ret = t30;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint64_t gm_f_decimal_bits_c63p8nv(void * a0, uint32_t a1, uint32_t a2, int64_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_decimal_bits_c63p8nv F;
    void * gm_l0; /* a */
    uint32_t gm_l1; /* mant_bits */
    uint32_t gm_l2; /* exp_bits */
    int64_t gm_l3; /* bias */
    int64_t gm_l4; /* emax */
    uint64_t gm_l5; /* inf */
    int64_t gm_l6; /* exp */
    int64_t gm_l7; /* n */
    int64_t gm_l8; /* n */
    int64_t gm_l9; /* n */
    uint64_t gm_l10; /* mant */
    GM_STACK_CHECK_SHALLOW(&F, 895u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint32_t t8 = gm_l2;
    unsigned __int128 n9 = (unsigned __int128)t8;
    if (n9 >= 64) gm_trap_shift((uint64_t)n9, "i64", gm_src3d0v42kavhv7, 606, 14);
    int64_t r10 = (int64_t)((uint64_t)((int64_t)1LL) << (int)n9);
    bool o11 = (int64_t)(r10 >> (int)n9) != ((int64_t)1LL);
    if (o11) gm_trap("integer overflow in `<<`", gm_src3d0v42kavhv7, 606, 14);
    int64_t t12 = r10;
    int64_t r13; bool o14 = __builtin_sub_overflow(t12, ((int64_t)1LL), &r13);
    if (o14) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 606, 13);
    int64_t t15 = r13;
    gm_l4 = t15;
    int64_t t16 = gm_l4;
    uint64_t t17 = (uint64_t)t16;
    uint32_t t18 = gm_l1;
    unsigned __int128 n19 = (unsigned __int128)t18;
    if (n19 >= 64) gm_trap_shift((uint64_t)n19, "u64", gm_src3d0v42kavhv7, 607, 16);
    uint64_t r20 = (uint64_t)((uint64_t)t17 << (int)n19);
    bool o21 = (uint64_t)(r20 >> (int)n19) != t17;
    if (o21) gm_trap("integer overflow in `<<`", gm_src3d0v42kavhv7, 607, 16);
    uint64_t t22 = r20;
    gm_l5 = t22;
    void * t23 = gm_l0;
    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)t23) + 800));
    uint8_t t25 = ((t24 == ((uint64_t)0ULL)));
    if (t25) {
        F.ret = ((uint64_t)0ULL);
        goto gm_fret;
    }
    void * t26 = gm_l0;
    int64_t t27 = GM_LD(int64_t, (((uint8_t *)t26) + 808));
    uint8_t t28 = (t27 > ((int64_t)310LL));
    if (t28) {
        uint64_t t29 = gm_l5;
        F.ret = t29;
        goto gm_fret;
    }
    void * t30 = gm_l0;
    int64_t t31 = GM_LD(int64_t, (((uint8_t *)t30) + 808));
    uint8_t t32 = (t31 < ((int64_t)-330LL));
    if (t32) {
        F.ret = ((uint64_t)0ULL);
        goto gm_fret;
    }
    gm_l6 = ((int64_t)0LL);
    {
        for (;;) {
            void * t33 = gm_l0;
            int64_t t34 = GM_LD(int64_t, (((uint8_t *)t33) + 808));
            uint8_t t35 = (t34 > ((int64_t)0LL));
            if (!t35) {
                goto gm_lb1;
            }
            {
                gm_l7 = ((int64_t)27LL);
                void * t36 = gm_l0;
                int64_t t37 = GM_LD(int64_t, (((uint8_t *)t36) + 808));
                uint8_t t38 = (t37 < ((int64_t)9LL));
                if (t38) {
                    void * t39 = gm_l0;
                    int64_t t40 = GM_LD(int64_t, (((uint8_t *)t39) + 808));
                    if (!((int64_t)(t40) >= 0)) gm_trap("integer conversion out of range", gm_src3d0v42kavhv7, 615, 34);
                    uint64_t t41 = (uint64_t)t40;
                    if ((uintptr_t)t41 >= (uintptr_t)(((uint64_t)9ULL))) gm_trap_index((uintptr_t)t41, ((uint64_t)9ULL), gm_src3d0v42kavhv7, 615, 27);
                    int64_t t42 = GM_LD(int64_t, (((uint8_t *)gm_chv3533b78v) + (uintptr_t)t41 * 8));
                    gm_l7 = t42;
                }
                void * t43 = gm_l0;
                int64_t t44 = gm_l7;
                if (t44 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 616, 18);
                int64_t t45 = (int64_t)((uint64_t)0 - (uint64_t)t44);
                gm_f_shift_3amrqim(t43, t45);
                int64_t t46 = gm_l6;
                int64_t t47 = gm_l7;
                int64_t r48; bool o49 = __builtin_add_overflow(t46, t47, &r48);
                if (o49) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 617, 9);
                int64_t t50 = r48;
                gm_l6 = t50;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        for (;;) {
            void * t51 = gm_l0;
            int64_t t52 = GM_LD(int64_t, (((uint8_t *)t51) + 808));
            uint8_t t53 = (t52 < ((int64_t)0LL));
            if (t53) {
                gm_l11 = ((uint8_t)1);
            } else {
                void * t54 = gm_l0;
                int64_t t55 = GM_LD(int64_t, (((uint8_t *)t54) + 808));
                uint8_t t56 = ((t55 == ((int64_t)0LL)));
                if (t56) {
                    void * t57 = gm_l0;
                    uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)t57) + (uintptr_t)((uint64_t)0ULL) * 1));
                    uint8_t t59 = (t58 < ((uint8_t)5ULL));
                    gm_l12 = t59;
                } else {
                    gm_l12 = ((uint8_t)0);
                }
                uint8_t t60 = gm_l12;
                gm_l11 = t60;
            }
            uint8_t t61 = gm_l11;
            if (!t61) {
                goto gm_lb4;
            }
            {
                gm_l8 = ((int64_t)27LL);
                void * t62 = gm_l0;
                int64_t t63 = GM_LD(int64_t, (((uint8_t *)t62) + 808));
                if (t63 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 621, 12);
                int64_t t64 = (int64_t)((uint64_t)0 - (uint64_t)t63);
                uint8_t t65 = (t64 < ((int64_t)9LL));
                if (t65) {
                    void * t66 = gm_l0;
                    int64_t t67 = GM_LD(int64_t, (((uint8_t *)t66) + 808));
                    if (t67 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 621, 36);
                    int64_t t68 = (int64_t)((uint64_t)0 - (uint64_t)t67);
                    if (!((int64_t)(t68) >= 0)) gm_trap("integer conversion out of range", gm_src3d0v42kavhv7, 621, 35);
                    uint64_t t69 = (uint64_t)t68;
                    if ((uintptr_t)t69 >= (uintptr_t)(((uint64_t)9ULL))) gm_trap_index((uintptr_t)t69, ((uint64_t)9ULL), gm_src3d0v42kavhv7, 621, 28);
                    int64_t t70 = GM_LD(int64_t, (((uint8_t *)gm_chv3533b78v) + (uintptr_t)t69 * 8));
                    gm_l8 = t70;
                }
                void * t71 = gm_l0;
                int64_t t72 = gm_l8;
                gm_f_shift_3amrqim(t71, t72);
                int64_t t73 = gm_l6;
                int64_t t74 = gm_l8;
                int64_t r75; bool o76 = __builtin_sub_overflow(t73, t74, &r75);
                if (o76) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 623, 9);
                int64_t t77 = r75;
                gm_l6 = t77;
            }
gm_lb6:;
        }
    }
gm_lb4:;
    int64_t t78 = gm_l6;
    int64_t r79; bool o80 = __builtin_sub_overflow(t78, ((int64_t)1LL), &r79);
    if (o80) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 626, 5);
    int64_t t81 = r79;
    gm_l6 = t81;
    int64_t t82 = gm_l6;
    int64_t t83 = gm_l3;
    int64_t r84; bool o85 = __builtin_add_overflow(t83, ((int64_t)1LL), &r84);
    if (o85) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 628, 14);
    int64_t t86 = r84;
    uint8_t t87 = (t82 < t86);
    if (t87) {
        int64_t t88 = gm_l3;
        int64_t r89; bool o90 = __builtin_add_overflow(t88, ((int64_t)1LL), &r89);
        if (o90) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 629, 14);
        int64_t t91 = r89;
        int64_t t92 = gm_l6;
        int64_t r93; bool o94 = __builtin_sub_overflow(t91, t92, &r93);
        if (o94) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 629, 14);
        int64_t t95 = r93;
        gm_l9 = t95;
        void * t96 = gm_l0;
        int64_t t97 = gm_l9;
        if (t97 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 630, 18);
        int64_t t98 = (int64_t)((uint64_t)0 - (uint64_t)t97);
        gm_f_shift_3amrqim(t96, t98);
        int64_t t99 = gm_l6;
        int64_t t100 = gm_l9;
        int64_t r101; bool o102 = __builtin_add_overflow(t99, t100, &r101);
        if (o102) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 631, 9);
        int64_t t103 = r101;
        gm_l6 = t103;
    }
    int64_t t104 = gm_l6;
    int64_t t105 = gm_l3;
    int64_t r106; bool o107 = __builtin_sub_overflow(t104, t105, &r106);
    if (o107) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 633, 8);
    int64_t t108 = r106;
    int64_t t109 = gm_l4;
    uint8_t t110 = (t108 >= t109);
    if (t110) {
        uint64_t t111 = gm_l5;
        F.ret = t111;
        goto gm_fret;
    }
    void * t112 = gm_l0;
    uint32_t t113 = gm_l1;
    int64_t t114 = (int64_t)t113;
    int64_t r115; bool o116 = __builtin_add_overflow(((int64_t)1LL), t114, &r115);
    if (o116) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 635, 14);
    int64_t t117 = r115;
    gm_f_shift_3amrqim(t112, t117);
    void * t118 = gm_l0;
    uint64_t t119 = gm_f_rounded_integer_f0bb6k4(t118);
    gm_l10 = t119;
    uint64_t t120 = gm_l10;
    uint32_t t121 = gm_l1;
    unsigned __int128 n122 = (unsigned __int128)t121;
    if (n122 >= 64) gm_trap_shift((uint64_t)n122, "u64", gm_src3d0v42kavhv7, 637, 16);
    uint64_t r123 = (uint64_t)((uint64_t)((uint64_t)2ULL) << (int)n122);
    bool o124 = (uint64_t)(r123 >> (int)n122) != ((uint64_t)2ULL);
    if (o124) gm_trap("integer overflow in `<<`", gm_src3d0v42kavhv7, 637, 16);
    uint64_t t125 = r123;
    uint8_t t126 = ((t120 == t125));
    if (t126) {
        uint64_t t127 = gm_l10;
        unsigned __int128 n128 = (unsigned __int128)((uint64_t)1ULL);
        if (n128 >= 64) gm_trap_shift((uint64_t)n128, "u64", gm_src3d0v42kavhv7, 639, 9);
        uint64_t t129 = (uint64_t)(t127 >> (int)n128);
        gm_l10 = t129;
        int64_t t130 = gm_l6;
        int64_t r131; bool o132 = __builtin_add_overflow(t130, ((int64_t)1LL), &r131);
        if (o132) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 640, 9);
        int64_t t133 = r131;
        gm_l6 = t133;
        int64_t t134 = gm_l6;
        int64_t t135 = gm_l3;
        int64_t r136; bool o137 = __builtin_sub_overflow(t134, t135, &r136);
        if (o137) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 641, 12);
        int64_t t138 = r136;
        int64_t t139 = gm_l4;
        uint8_t t140 = (t138 >= t139);
        if (t140) {
            uint64_t t141 = gm_l5;
            F.ret = t141;
            goto gm_fret;
        }
    }
    uint64_t t142 = gm_l10;
    uint32_t t143 = gm_l1;
    unsigned __int128 n144 = (unsigned __int128)t143;
    if (n144 >= 64) gm_trap_shift((uint64_t)n144, "u64", gm_src3d0v42kavhv7, 644, 16);
    uint64_t r145 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n144);
    bool o146 = (uint64_t)(r145 >> (int)n144) != ((uint64_t)1ULL);
    if (o146) gm_trap("integer overflow in `<<`", gm_src3d0v42kavhv7, 644, 16);
    uint64_t t147 = r145;
    uint64_t t148 = (uint64_t)(t142 & t147);
    uint8_t t149 = ((t148 == ((uint64_t)0ULL)));
    if (t149) {
        int64_t t150 = gm_l3;
        gm_l6 = t150;
    }
    uint64_t t151 = gm_l10;
    uint32_t t152 = gm_l1;
    unsigned __int128 n153 = (unsigned __int128)t152;
    if (n153 >= 64) gm_trap_shift((uint64_t)n153, "u64", gm_src3d0v42kavhv7, 645, 22);
    uint64_t r154 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n153);
    bool o155 = (uint64_t)(r154 >> (int)n153) != ((uint64_t)1ULL);
    if (o155) gm_trap("integer overflow in `<<`", gm_src3d0v42kavhv7, 645, 22);
    uint64_t t156 = r154;
    uint64_t r157; bool o158 = __builtin_sub_overflow(t156, ((uint64_t)1ULL), &r157);
    if (o158) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 645, 21);
    uint64_t t159 = r157;
    uint64_t t160 = (uint64_t)(t151 & t159);
    int64_t t161 = gm_l6;
    int64_t t162 = gm_l3;
    int64_t r163; bool o164 = __builtin_sub_overflow(t161, t162, &r163);
    if (o164) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 645, 53);
    int64_t t165 = r163;
    uint64_t t166 = (uint64_t)t165;
    uint32_t t167 = gm_l1;
    unsigned __int128 n168 = (unsigned __int128)t167;
    if (n168 >= 64) gm_trap_shift((uint64_t)n168, "u64", gm_src3d0v42kavhv7, 645, 52);
    uint64_t r169 = (uint64_t)((uint64_t)t166 << (int)n168);
    bool o170 = (uint64_t)(r169 >> (int)n168) != t166;
    if (o170) gm_trap("integer overflow in `<<`", gm_src3d0v42kavhv7, 645, 52);
    uint64_t t171 = r169;
    uint64_t t172 = (uint64_t)(t160 | t171);
    F.ret = t172;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_eq_ignore_case_qqsqlkn(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_eq_ignore_case_qqsqlkn F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 177u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t9 = (!(t7 == t8));
    if (t9) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l2 = t10;
    {
        for (;;) {
            uint64_t t11 = gm_l3;
            uint64_t t12 = gm_l2;
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t14 = gm_l3;
                        gm_l4 = t14;
                        void * t15 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t17 = gm_l4;
                        uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)t15) + (uintptr_t)t17 * 1));
                        uint8_t t19 = gm_f_to_lower_0fu6efk(t18);
                        void * t20 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t22 = gm_l4;
                        if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_src3d0v42kavhv7, 282, 55);
                        uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)t20) + (uintptr_t)t22 * 1));
                        uint8_t t24 = gm_f_to_lower_0fu6efk(t23);
                        uint8_t t25 = (!(t19 == t24));
                        if (t25) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src3d0v42kavhv7, 281, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t26 = gm_l3;
            uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)1ULL), &r27);
            uint64_t t29 = r27;
            gm_l3 = t29;
        }
    }
gm_lb1:;
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fields_ojgi3et(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fields_ojgi3et F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* i */
    uint64_t gm_l2; /* start */
    GM_STACK_CHECK(&F, 248u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    for (;;) {
                        uint64_t t11 = gm_l1;
                        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t13 = (t11 < t12);
                        if (!t13) {
                            goto gm_lb4;
                        }
                        void * t14 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t16 = gm_l1;
                        uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t14) + (uintptr_t)t16 * 1));
                        uint8_t t18 = gm_f_is_space_uen38t5(t17);
                        if (!t18) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t19 = gm_l1;
                            uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)1ULL), &r20);
                            if (o21) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 266, 52);
                            uint64_t t22 = r20;
                            gm_l1 = t22;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t23 = gm_l1;
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t25 = (t23 >= t24);
                if (t25) {
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
                uint64_t t26 = gm_l1;
                gm_l2 = t26;
                {
                    for (;;) {
                        uint64_t t27 = gm_l1;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t29 = (t27 < t28);
                        if (!t29) {
                            goto gm_lb7;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l1;
                        uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t32 * 1));
                        uint8_t t34 = gm_f_is_space_uen38t5(t33);
                        uint8_t t35 = (uint8_t)!t34;
                        if (!t35) {
                            goto gm_lb7;
                        }
                        {
                            uint64_t t36 = gm_l1;
                            uint64_t r37; bool o38 = __builtin_add_overflow(t36, ((uint64_t)1ULL), &r37);
                            if (o38) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 269, 56);
                            uint64_t t39 = r37;
                            gm_l1 = t39;
                        }
gm_lb9:;
                    }
                }
gm_lb7:;
                void * t40 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t42 = gm_l2;
                uint64_t t43 = gm_l1;
                uint64_t t44 = (uintptr_t)t42;
                uint64_t t45 = (uintptr_t)t43;
                if (t44 > t45 || t45 > (uintptr_t)t41) gm_trap_slice(t44, t45, t41, gm_src3d0v42kavhv7, 270, 15);
                uint64_t t46 = ((uintptr_t)t43) - (uintptr_t)t42;
                gm_b16_8 t47;
                GM_ST(void *, (uint8_t *)&t47, (void *)(((uint8_t *)t40 + (uintptr_t)t42 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(t46));
                gm_node *pn48 = gm_find(cx, 993381376);
                if (!pn48) gm_trap("no handler installed for effect `Yield`", gm_src3d0v42kavhv7, 270, 9);
                gm_b0_1 t49;
                t49 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))pn48->clauses[0])(pn48->env, pn48->hctx, pn48, t47);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fields_ojgi3et_sfcmm6t(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fields_ojgi3et F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* i */
    uint64_t gm_l2; /* start */
    GM_STACK_CHECK(&F, 248u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    for (;;) {
                        uint64_t t11 = gm_l1;
                        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t13 = (t11 < t12);
                        if (!t13) {
                            goto gm_lb4;
                        }
                        void * t14 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t16 = gm_l1;
                        uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t14) + (uintptr_t)t16 * 1));
                        uint8_t t18 = gm_f_is_space_uen38t5(t17);
                        if (!t18) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t19 = gm_l1;
                            uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)1ULL), &r20);
                            if (o21) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 266, 52);
                            uint64_t t22 = r20;
                            gm_l1 = t22;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t23 = gm_l1;
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t25 = (t23 >= t24);
                if (t25) {
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
                uint64_t t26 = gm_l1;
                gm_l2 = t26;
                {
                    for (;;) {
                        uint64_t t27 = gm_l1;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t29 = (t27 < t28);
                        if (!t29) {
                            goto gm_lb7;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l1;
                        uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t32 * 1));
                        uint8_t t34 = gm_f_is_space_uen38t5(t33);
                        uint8_t t35 = (uint8_t)!t34;
                        if (!t35) {
                            goto gm_lb7;
                        }
                        {
                            uint64_t t36 = gm_l1;
                            uint64_t r37; bool o38 = __builtin_add_overflow(t36, ((uint64_t)1ULL), &r37);
                            if (o38) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 269, 56);
                            uint64_t t39 = r37;
                            gm_l1 = t39;
                        }
gm_lb9:;
                    }
                }
gm_lb7:;
                void * t40 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t42 = gm_l2;
                uint64_t t43 = gm_l1;
                uint64_t t44 = (uintptr_t)t42;
                uint64_t t45 = (uintptr_t)t43;
                if (t44 > t45 || t45 > (uintptr_t)t41) gm_trap_slice(t44, t45, t41, gm_src3d0v42kavhv7, 270, 15);
                uint64_t t46 = ((uintptr_t)t43) - (uintptr_t)t42;
                gm_b16_8 t47;
                GM_ST(void *, (uint8_t *)&t47, (void *)(((uint8_t *)t40 + (uintptr_t)t42 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(t46));
                gm_b0_1 t48 = gm_f_for_body_ui39jfe(cx->env, cx->hctx, cx, t47);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fields_ojgi3et_sn0ag7h(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fields_ojgi3et F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* i */
    uint64_t gm_l2; /* start */
    GM_STACK_CHECK(&F, 248u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    for (;;) {
                        uint64_t t11 = gm_l1;
                        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t13 = (t11 < t12);
                        if (!t13) {
                            goto gm_lb4;
                        }
                        void * t14 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t16 = gm_l1;
                        uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t14) + (uintptr_t)t16 * 1));
                        uint8_t t18 = gm_f_is_space_uen38t5(t17);
                        if (!t18) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t19 = gm_l1;
                            uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)1ULL), &r20);
                            if (o21) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 266, 52);
                            uint64_t t22 = r20;
                            gm_l1 = t22;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t23 = gm_l1;
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t25 = (t23 >= t24);
                if (t25) {
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
                uint64_t t26 = gm_l1;
                gm_l2 = t26;
                {
                    for (;;) {
                        uint64_t t27 = gm_l1;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t29 = (t27 < t28);
                        if (!t29) {
                            goto gm_lb7;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l1;
                        uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t32 * 1));
                        uint8_t t34 = gm_f_is_space_uen38t5(t33);
                        uint8_t t35 = (uint8_t)!t34;
                        if (!t35) {
                            goto gm_lb7;
                        }
                        {
                            uint64_t t36 = gm_l1;
                            uint64_t r37; bool o38 = __builtin_add_overflow(t36, ((uint64_t)1ULL), &r37);
                            if (o38) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 269, 56);
                            uint64_t t39 = r37;
                            gm_l1 = t39;
                        }
gm_lb9:;
                    }
                }
gm_lb7:;
                void * t40 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t42 = gm_l2;
                uint64_t t43 = gm_l1;
                uint64_t t44 = (uintptr_t)t42;
                uint64_t t45 = (uintptr_t)t43;
                if (t44 > t45 || t45 > (uintptr_t)t41) gm_trap_slice(t44, t45, t41, gm_src3d0v42kavhv7, 270, 15);
                uint64_t t46 = ((uintptr_t)t43) - (uintptr_t)t42;
                gm_b16_8 t47;
                GM_ST(void *, (uint8_t *)&t47, (void *)(((uint8_t *)t40 + (uintptr_t)t42 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(t46));
                gm_b0_1 t48 = gm_f_for_body_madjcvh(cx->env, cx->hctx, cx, t47);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fields_ojgi3et_sq5308c(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fields_ojgi3et F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* i */
    uint64_t gm_l2; /* start */
    GM_STACK_CHECK(&F, 248u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    for (;;) {
                        uint64_t t11 = gm_l1;
                        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t13 = (t11 < t12);
                        if (!t13) {
                            goto gm_lb4;
                        }
                        void * t14 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t16 = gm_l1;
                        uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t14) + (uintptr_t)t16 * 1));
                        uint8_t t18 = gm_f_is_space_uen38t5(t17);
                        if (!t18) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t19 = gm_l1;
                            uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)1ULL), &r20);
                            if (o21) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 266, 52);
                            uint64_t t22 = r20;
                            gm_l1 = t22;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t23 = gm_l1;
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t25 = (t23 >= t24);
                if (t25) {
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
                uint64_t t26 = gm_l1;
                gm_l2 = t26;
                {
                    for (;;) {
                        uint64_t t27 = gm_l1;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t29 = (t27 < t28);
                        if (!t29) {
                            goto gm_lb7;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l1;
                        uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t32 * 1));
                        uint8_t t34 = gm_f_is_space_uen38t5(t33);
                        uint8_t t35 = (uint8_t)!t34;
                        if (!t35) {
                            goto gm_lb7;
                        }
                        {
                            uint64_t t36 = gm_l1;
                            uint64_t r37; bool o38 = __builtin_add_overflow(t36, ((uint64_t)1ULL), &r37);
                            if (o38) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 269, 56);
                            uint64_t t39 = r37;
                            gm_l1 = t39;
                        }
gm_lb9:;
                    }
                }
gm_lb7:;
                void * t40 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t42 = gm_l2;
                uint64_t t43 = gm_l1;
                uint64_t t44 = (uintptr_t)t42;
                uint64_t t45 = (uintptr_t)t43;
                if (t44 > t45 || t45 > (uintptr_t)t41) gm_trap_slice(t44, t45, t41, gm_src3d0v42kavhv7, 270, 15);
                uint64_t t46 = ((uintptr_t)t43) - (uintptr_t)t42;
                gm_b16_8 t47;
                GM_ST(void *, (uint8_t *)&t47, (void *)(((uint8_t *)t40 + (uintptr_t)t42 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(t46));
                gm_b0_1 t48 = gm_f_for_body_1063u09(cx->env, cx->hctx, cx, t47);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fields_ojgi3et_sroqsp4(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fields_ojgi3et F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* i */
    uint64_t gm_l2; /* start */
    GM_STACK_CHECK(&F, 248u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    for (;;) {
                        uint64_t t11 = gm_l1;
                        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t13 = (t11 < t12);
                        if (!t13) {
                            goto gm_lb4;
                        }
                        void * t14 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t16 = gm_l1;
                        uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t14) + (uintptr_t)t16 * 1));
                        uint8_t t18 = gm_f_is_space_uen38t5(t17);
                        if (!t18) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t19 = gm_l1;
                            uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)1ULL), &r20);
                            if (o21) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 266, 52);
                            uint64_t t22 = r20;
                            gm_l1 = t22;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t23 = gm_l1;
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t25 = (t23 >= t24);
                if (t25) {
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
                uint64_t t26 = gm_l1;
                gm_l2 = t26;
                {
                    for (;;) {
                        uint64_t t27 = gm_l1;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t29 = (t27 < t28);
                        if (!t29) {
                            goto gm_lb7;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l1;
                        uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t32 * 1));
                        uint8_t t34 = gm_f_is_space_uen38t5(t33);
                        uint8_t t35 = (uint8_t)!t34;
                        if (!t35) {
                            goto gm_lb7;
                        }
                        {
                            uint64_t t36 = gm_l1;
                            uint64_t r37; bool o38 = __builtin_add_overflow(t36, ((uint64_t)1ULL), &r37);
                            if (o38) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 269, 56);
                            uint64_t t39 = r37;
                            gm_l1 = t39;
                        }
gm_lb9:;
                    }
                }
gm_lb7:;
                void * t40 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t42 = gm_l2;
                uint64_t t43 = gm_l1;
                uint64_t t44 = (uintptr_t)t42;
                uint64_t t45 = (uintptr_t)t43;
                if (t44 > t45 || t45 > (uintptr_t)t41) gm_trap_slice(t44, t45, t41, gm_src3d0v42kavhv7, 270, 15);
                uint64_t t46 = ((uintptr_t)t43) - (uintptr_t)t42;
                gm_b16_8 t47;
                GM_ST(void *, (uint8_t *)&t47, (void *)(((uint8_t *)t40 + (uintptr_t)t42 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(t46));
                gm_b0_1 t48 = gm_f_for_body_621o1go(cx->env, cx->hctx, cx, t47);
            }
gm_lb3:;
        }
    }
gm_lb1:;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_byte_311tun2(gm_b16_8 a0, uint8_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_byte_311tun2 F;
    gm_b16_8 gm_l0; /* s */
    uint8_t gm_l1; /* c */
    uint64_t gm_l2; /* i */
    gm_tloli3q8gou6k gm_l3; /* want */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* j */
    GM_STACK_CHECK_SHALLOW(&F, 472u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = ((uint64_t)0ULL);
    uint8_t t10 = gm_l1;
    gm_tloli3q8gou6k t11;
    __typeof__(((gm_v32u8){0} + (uint8_t)(t10))) v12 = ((gm_v32u8){0} + (uint8_t)(t10)); memcpy(&t11, &v12, sizeof t11);
    gm_l3 = t11;
    {
        for (;;) {
            uint64_t t13 = gm_l2;
            uint64_t r14; bool o15 = __builtin_add_overflow(t13, ((uint64_t)32ULL), &r14);
            if (o15) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 105, 11);
            uint64_t t16 = r14;
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t18 = (t16 <= t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                {
                    void * t19 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t21 = gm_l2;
                    uint64_t t22 = (uintptr_t)t21;
                    uint64_t t23 = (uintptr_t)t20;
                    if (t22 > t23 || t23 > (uintptr_t)t20) gm_trap_slice(t22, t23, t20, gm_src3d0v42kavhv7, 106, 21);
                    uint64_t t24 = ((uintptr_t)t20) - (uintptr_t)t21;
                    gm_b16_8 t25;
                    GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t19 + (uintptr_t)t21 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
                    if ((uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t25) + 8)) < 32) gm_trap_lanes("load", 32, GM_LD(uintptr_t, ((uint8_t *)&t25) + 8), gm_src3d0v42kavhv7, 106, 12);
                    gm_tloli3q8gou6k t26;
                    memcpy(&t26, GM_LD(void *, ((uint8_t *)&t25)), 32);
                    gm_tloli3q8gou6k t27 = GM_LD(gm_tloli3q8gou6k, ((uint8_t *)&gm_l3));
                    gm_v32u8 v28; memcpy(&v28, ((uint8_t *)&t26), sizeof v28);
                    gm_v32u8 v29; memcpy(&v29, ((uint8_t *)&t27), sizeof v29);
                    gm_v32i8 c30 = (gm_v32i8)(v28 == v29);
                    gm_tloli3q8gou6k t31;
                    __typeof__((__builtin_convertvector(c30, gm_v32u8) & 1)) v32 = (__builtin_convertvector(c30, gm_v32u8) & 1); memcpy(&t31, &v32, sizeof t31);
                    uint8_t t33 = (uint8_t)((GM_LD(uint64_t, (uint8_t *)((uint8_t *)&t31) + 0) | GM_LD(uint64_t, (uint8_t *)((uint8_t *)&t31) + 8) | GM_LD(uint64_t, (uint8_t *)((uint8_t *)&t31) + 16) | GM_LD(uint64_t, (uint8_t *)((uint8_t *)&t31) + 24)) != 0);
                    if (t33) {
                        goto gm_lb1;
                    }
                }
                uint64_t t34 = gm_l2;
                uint64_t r35; bool o36 = __builtin_add_overflow(t34, ((uint64_t)32ULL), &r35);
                if (o36) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 107, 9);
                uint64_t t37 = r35;
                gm_l2 = t37;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t38 = gm_l2;
    gm_l5 = t38;
    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l4 = t39;
    {
        for (;;) {
            uint64_t t40 = gm_l5;
            uint64_t t41 = gm_l4;
            uint8_t t42 = (t40 < t41);
            if (!t42) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t43 = gm_l5;
                        gm_l6 = t43;
                        void * t44 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t46 = gm_l6;
                        uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)t44) + (uintptr_t)t46 * 1));
                        uint8_t t48 = gm_l1;
                        uint8_t t49 = ((t47 == t48));
                        if (t49) {
                            uint64_t t50 = gm_l6;
                            gm_tf5srh4mp4b3i t51;
                            GM_ST(uint8_t, (uint8_t *)&t51 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t51 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t51 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t51), t50);
                            ((uint8_t *)&t51)[8] = 1;
                            F.ret = t51;
                            goto gm_fret;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_src3d0v42kavhv7, 109, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t52 = gm_l5;
            uint64_t r53; bool o54 = __builtin_add_overflow(t52, ((uint64_t)1ULL), &r53);
            uint64_t t55 = r53;
            gm_l5 = t55;
        }
    }
gm_lb4:;
    gm_tf5srh4mp4b3i t56;
    memset(&t56, 0, sizeof t56);
    F.ret = t56;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_ignore_case_bt2enjl(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_ignore_case_bt2enjl F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* needle */
    uint64_t gm_l2; /* last */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 315u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t7 = (t5 > t6);
    if (t7) {
        gm_tf5srh4mp4b3i t8;
        memset(&t8, 0, sizeof t8);
        F.ret = t8;
        goto gm_fret;
    }
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t r11; bool o12 = __builtin_sub_overflow(t9, t10, &r11);
    if (o12) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 134, 13);
    uint64_t t13 = r11;
    gm_l2 = t13;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t14 = gm_l3;
            uint64_t t15 = gm_l2;
            uint8_t t16 = (t14 <= t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t19 = gm_l3;
                uint64_t t20 = gm_l3;
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t r22; bool o23 = __builtin_add_overflow(t20, t21, &r22);
                if (o23) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 137, 32);
                uint64_t t24 = r22;
                uint64_t t25 = (uintptr_t)t19;
                uint64_t t26 = (uintptr_t)t24;
                if (t25 > t26 || t26 > (uintptr_t)t18) gm_trap_slice(t25, t26, t18, gm_src3d0v42kavhv7, 137, 27);
                uint64_t t27 = ((uintptr_t)t24) - (uintptr_t)t19;
                gm_b16_8 t28;
                GM_ST(void *, (uint8_t *)&t28, (void *)(((uint8_t *)t17 + (uintptr_t)t19 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(t27));
                gm_b16_8 t29 = gm_l1;
                uint8_t t30 = gm_f_eq_ignore_case_qqsqlkn(t28, t29);
                if (t30) {
                    uint64_t t31 = gm_l3;
                    gm_tf5srh4mp4b3i t32;
                    GM_ST(uint8_t, (uint8_t *)&t32 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t32 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t32 + 12, 0);
                    GM_ST(uint64_t, ((uint8_t *)&t32), t31);
                    ((uint8_t *)&t32)[8] = 1;
                    F.ret = t32;
                    goto gm_fret;
                }
                uint64_t t33 = gm_l3;
                uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
                if (o35) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 138, 9);
                uint64_t t36 = r34;
                gm_l3 = t36;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t37;
    memset(&t37, 0, sizeof t37);
    F.ret = t37;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_nab29co(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_nab29co F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* needle */
    uint64_t gm_l2; /* last */
    uint64_t gm_l3; /* i */
    gm_t9s1tiskrmg88 gm_l4; /* first */
    gm_t9s1tiskrmg88 gm_l5; /* final */
    uint64_t gm_l6; /* end */
    gm_t9s1tiskrmg88 gm_l7; /* hits */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* j */
    GM_STACK_CHECK_SHALLOW(&F, 1033u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t19 = (t17 > t18);
    if (t19) {
        gm_tf5srh4mp4b3i t20;
        memset(&t20, 0, sizeof t20);
        F.ret = t20;
        goto gm_fret;
    }
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t22 = ((t21 == ((uint64_t)0ULL)));
    if (t22) {
        gm_tf5srh4mp4b3i t23;
        GM_ST(uint8_t, (uint8_t *)&t23 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t23 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t23 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t23), ((uint64_t)0ULL));
        ((uint8_t *)&t23)[8] = 1;
        F.ret = t23;
        goto gm_fret;
    }
    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t25 = ((t24 == ((uint64_t)1ULL)));
    if (t25) {
        gm_b16_8 t26 = gm_l0;
        void * t27 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t28)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t28, gm_src3d0v42kavhv7, 75, 46);
        uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)t27) + (uintptr_t)((uint64_t)0ULL) * 1));
        gm_tf5srh4mp4b3i t30 = gm_f_find_byte_311tun2(t26, t29);
        F.ret = t30;
        goto gm_fret;
    }
    uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t r33; bool o34 = __builtin_sub_overflow(t31, t32, &r33);
    if (o34) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 76, 13);
    uint64_t t35 = r33;
    gm_l2 = t35;
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t36 = gm_l2;
    uint8_t t37 = (t36 >= ((uint64_t)16ULL));
    if (t37) {
        void * t38 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t39, gm_src3d0v42kavhv7, 81, 28);
        uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)t38) + (uintptr_t)((uint64_t)0ULL) * 1));
        gm_t9s1tiskrmg88 t41;
        __typeof__(((gm_v16u8){0} + (uint8_t)(t40))) v42 = ((gm_v16u8){0} + (uint8_t)(t40)); memcpy(&t41, &v42, sizeof t41);
        gm_l4 = t41;
        void * t43 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t r46; bool o47 = __builtin_sub_overflow(t45, ((uint64_t)1ULL), &r46);
        if (o47) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 82, 35);
        uint64_t t48 = r46;
        if ((uintptr_t)t48 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t48, t44, gm_src3d0v42kavhv7, 82, 28);
        uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)t43) + (uintptr_t)t48 * 1));
        gm_t9s1tiskrmg88 t50;
        __typeof__(((gm_v16u8){0} + (uint8_t)(t49))) v51 = ((gm_v16u8){0} + (uint8_t)(t49)); memcpy(&t50, &v51, sizeof t50);
        gm_l5 = t50;
        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t r53; bool o54 = __builtin_sub_overflow(t52, ((uint64_t)1ULL), &r53);
        if (o54) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 83, 16);
        uint64_t t55 = r53;
        gm_l6 = t55;
        {
            for (;;) {
                uint64_t t56 = gm_l3;
                uint64_t r57; bool o58 = __builtin_add_overflow(t56, ((uint64_t)16ULL), &r57);
                if (o58) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 84, 15);
                uint64_t t59 = r57;
                uint64_t t60 = gm_l2;
                uint64_t r61; bool o62 = __builtin_add_overflow(t60, ((uint64_t)1ULL), &r61);
                if (o62) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 84, 25);
                uint64_t t63 = r61;
                uint8_t t64 = (t59 <= t63);
                if (!t64) {
                    goto gm_lb1;
                }
                {
                    void * t65 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t67 = gm_l3;
                    uint64_t t68 = (uintptr_t)t67;
                    uint64_t t69 = (uintptr_t)t66;
                    if (t68 > t69 || t69 > (uintptr_t)t66) gm_trap_slice(t68, t69, t66, gm_src3d0v42kavhv7, 85, 30);
                    uint64_t t70 = ((uintptr_t)t66) - (uintptr_t)t67;
                    gm_b16_8 t71;
                    GM_ST(void *, (uint8_t *)&t71, (void *)(((uint8_t *)t65 + (uintptr_t)t67 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(t70));
                    if ((uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t71) + 8)) < 16) gm_trap_lanes("load", 16, GM_LD(uintptr_t, ((uint8_t *)&t71) + 8), gm_src3d0v42kavhv7, 85, 21);
                    gm_t9s1tiskrmg88 t72;
                    memcpy(&t72, GM_LD(void *, ((uint8_t *)&t71)), 16);
                    gm_t9s1tiskrmg88 t73 = gm_l4;
                    gm_v16u8 v74; memcpy(&v74, ((uint8_t *)&t72), sizeof v74);
                    gm_v16u8 v75; memcpy(&v75, ((uint8_t *)&t73), sizeof v75);
                    gm_v16i8 c76 = (gm_v16i8)(v74 == v75);
                    gm_t9s1tiskrmg88 t77;
                    __typeof__((__builtin_convertvector(c76, gm_v16u8) & 1)) v78 = (__builtin_convertvector(c76, gm_v16u8) & 1); memcpy(&t77, &v78, sizeof t77);
                    void * t79 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t81 = gm_l3;
                    uint64_t t82 = gm_l6;
                    uint64_t r83; bool o84 = __builtin_add_overflow(t81, t82, &r83);
                    if (o84) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 85, 67);
                    uint64_t t85 = r83;
                    uint64_t t86 = (uintptr_t)t85;
                    uint64_t t87 = (uintptr_t)t80;
                    if (t86 > t87 || t87 > (uintptr_t)t80) gm_trap_slice(t86, t87, t80, gm_src3d0v42kavhv7, 85, 65);
                    uint64_t t88 = ((uintptr_t)t80) - (uintptr_t)t85;
                    gm_b16_8 t89;
                    GM_ST(void *, (uint8_t *)&t89, (void *)(((uint8_t *)t79 + (uintptr_t)t85 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(t88));
                    if ((uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t89) + 8)) < 16) gm_trap_lanes("load", 16, GM_LD(uintptr_t, ((uint8_t *)&t89) + 8), gm_src3d0v42kavhv7, 85, 56);
                    gm_t9s1tiskrmg88 t90;
                    memcpy(&t90, GM_LD(void *, ((uint8_t *)&t89)), 16);
                    gm_t9s1tiskrmg88 t91 = gm_l5;
                    gm_v16u8 v92; memcpy(&v92, ((uint8_t *)&t90), sizeof v92);
                    gm_v16u8 v93; memcpy(&v93, ((uint8_t *)&t91), sizeof v93);
                    gm_v16i8 c94 = (gm_v16i8)(v92 == v93);
                    gm_t9s1tiskrmg88 t95;
                    __typeof__((__builtin_convertvector(c94, gm_v16u8) & 1)) v96 = (__builtin_convertvector(c94, gm_v16u8) & 1); memcpy(&t95, &v96, sizeof t95);
                    gm_v16u8 v97; memcpy(&v97, ((uint8_t *)&t77), sizeof v97);
                    gm_v16u8 v98; memcpy(&v98, ((uint8_t *)&t95), sizeof v98);
                    gm_t9s1tiskrmg88 t99;
                    __typeof__((v97 & v98)) v100 = (v97 & v98); memcpy(&t99, &v100, sizeof t99);
                    gm_l7 = t99;
                    gm_t9s1tiskrmg88 t101 = gm_l7;
                    uint8_t t102 = (uint8_t)((GM_LD(uint64_t, (uint8_t *)((uint8_t *)&t101) + 0) | GM_LD(uint64_t, (uint8_t *)((uint8_t *)&t101) + 8)) != 0);
                    if (t102) {
                        gm_l9 = ((uint64_t)0ULL);
                        gm_l8 = ((uint64_t)16ULL);
                        {
                            for (;;) {
                                uint64_t t103 = gm_l9;
                                uint64_t t104 = gm_l8;
                                uint8_t t105 = (t103 < t104);
                                if (!t105) {
                                    goto gm_lb4;
                                }
                                {
                                    {
                                        {
                                            uint64_t t106 = gm_l9;
                                            gm_l10 = t106;
                                            {
                                                {
                                                    uint64_t t107 = gm_l10;
                                                    uint8_t t108 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + (uintptr_t)t107 * 1));
                                                    if (!t108) {
                                                        goto gm_lb10;
                                                    }
                                                    gm_b16_8 t109 = gm_l0;
                                                    gm_b16_8 t110 = gm_l1;
                                                    uint64_t t111 = gm_l3;
                                                    uint64_t t112 = gm_l10;
                                                    uint64_t r113; bool o114 = __builtin_add_overflow(t111, t112, &r113);
                                                    if (o114) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 88, 58);
                                                    uint64_t t115 = r113;
                                                    uint8_t t116 = gm_f_matches_at_jjpfr5u(t109, t110, t115);
                                                    if (!t116) {
                                                        goto gm_lb10;
                                                    }
                                                    uint64_t t117 = gm_l3;
                                                    uint64_t t118 = gm_l10;
                                                    uint64_t r119; bool o120 = __builtin_add_overflow(t117, t118, &r119);
                                                    if (o120) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 88, 74);
                                                    uint64_t t121 = r119;
                                                    gm_tf5srh4mp4b3i t122;
                                                    GM_ST(uint8_t, (uint8_t *)&t122 + 9, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t122 + 10, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t122 + 12, 0);
                                                    GM_ST(uint64_t, ((uint8_t *)&t122), t121);
                                                    ((uint8_t *)&t122)[8] = 1;
                                                    F.ret = t122;
                                                    goto gm_fret;
                                                }
gm_lb10:;
                                            }
gm_lb9:;
                                            goto gm_lb7;
                                        }
gm_lb8:;
                                        gm_trap("no match arm matched the scrutinee", gm_src3d0v42kavhv7, 87, 17);
                                    }
gm_lb7:;
                                }
gm_lb6:;
                                uint64_t t123 = gm_l9;
                                uint64_t r124; bool o125 = __builtin_add_overflow(t123, ((uint64_t)1ULL), &r124);
                                uint64_t t126 = r124;
                                gm_l9 = t126;
                            }
                        }
gm_lb4:;
                    }
                    uint64_t t127 = gm_l3;
                    uint64_t r128; bool o129 = __builtin_add_overflow(t127, ((uint64_t)16ULL), &r128);
                    if (o129) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 91, 13);
                    uint64_t t130 = r128;
                    gm_l3 = t130;
                }
gm_lb3:;
            }
        }
gm_lb1:;
    }
    {
        for (;;) {
            uint64_t t131 = gm_l3;
            uint64_t t132 = gm_l2;
            uint8_t t133 = (t131 <= t132);
            if (!t133) {
                goto gm_lb11;
            }
            {
                {
                    {
                        void * t134 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t136 = gm_l3;
                        if ((uintptr_t)t136 >= (uintptr_t)(t135)) gm_trap_index((uintptr_t)t136, t135, gm_src3d0v42kavhv7, 95, 12);
                        uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)t134) + (uintptr_t)t136 * 1));
                        void * t138 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t139)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t139, gm_src3d0v42kavhv7, 95, 20);
                        uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)t138) + (uintptr_t)((uint64_t)0ULL) * 1));
                        uint8_t t141 = ((t137 == t140));
                        if (!t141) {
                            goto gm_lb15;
                        }
                        gm_b16_8 t142 = gm_l0;
                        gm_b16_8 t143 = gm_l1;
                        uint64_t t144 = gm_l3;
                        uint8_t t145 = gm_f_matches_at_jjpfr5u(t142, t143, t144);
                        if (!t145) {
                            goto gm_lb15;
                        }
                        uint64_t t146 = gm_l3;
                        gm_tf5srh4mp4b3i t147;
                        GM_ST(uint8_t, (uint8_t *)&t147 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t147 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&t147 + 12, 0);
                        GM_ST(uint64_t, ((uint8_t *)&t147), t146);
                        ((uint8_t *)&t147)[8] = 1;
                        F.ret = t147;
                        goto gm_fret;
                    }
gm_lb15:;
                }
gm_lb14:;
                uint64_t t148 = gm_l3;
                uint64_t r149; bool o150 = __builtin_add_overflow(t148, ((uint64_t)1ULL), &r149);
                if (o150) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 96, 9);
                uint64_t t151 = r149;
                gm_l3 = t151;
            }
gm_lb13:;
        }
    }
gm_lb11:;
    gm_tf5srh4mp4b3i t152;
    memset(&t152, 0, sizeof t152);
    F.ret = t152;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_join_sfknljb F;
    gm_b16_8 gm_l0; /* parts */
    gm_b16_8 gm_l1; /* sep */
    uint64_t gm_l2; /* n */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    gm_b16_8 gm_l6; /* out */
    uint64_t gm_l7; /* at */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    GM_STACK_CHECK(&F, 700u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = ((uint64_t)0ULL);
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
                        uint8_t t18 = (t17 > ((uint64_t)0ULL));
                        if (t18) {
                            uint64_t t19 = gm_l2;
                            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t r21; bool o22 = __builtin_add_overflow(t19, t20, &r21);
                            if (o22) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 850, 20);
                            uint64_t t23 = r21;
                            gm_l2 = t23;
                        }
                        uint64_t t24 = gm_l2;
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t27 = gm_l5;
                        uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t25) + (uintptr_t)t27 * 16) + 8));
                        uint64_t r29; bool o30 = __builtin_add_overflow(t24, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 851, 9);
                        uint64_t t31 = r29;
                        gm_l2 = t31;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src3d0v42kavhv7, 849, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t32 = gm_l4;
            uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
            uint64_t t35 = r33;
            gm_l4 = t35;
        }
    }
gm_lb1:;
    uint64_t t36 = gm_l2;
    gm_b16_8 t37 = gm_f_make_2ip78bj((void *)NULL, cx, NULL, t36, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ktea0vhegjq)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t37;
    gm_l7 = ((uint64_t)0ULL);
    gm_l9 = ((uint64_t)0ULL);
    uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l8 = t38;
    {
        for (;;) {
            uint64_t t39 = gm_l9;
            uint64_t t40 = gm_l8;
            uint8_t t41 = (t39 < t40);
            if (!t41) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t42 = gm_l9;
                        gm_l10 = t42;
                        uint64_t t43 = gm_l10;
                        uint8_t t44 = (t43 > ((uint64_t)0ULL));
                        if (t44) {
                            void * t45 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint64_t t47 = gm_l7;
                            uint64_t t48 = gm_l7;
                            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t r50; bool o51 = __builtin_add_overflow(t48, t49, &r50);
                            if (o51) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 857, 21);
                            uint64_t t52 = r50;
                            uint64_t t53 = (uintptr_t)t47;
                            uint64_t t54 = (uintptr_t)t52;
                            if (t53 > t54 || t54 > (uintptr_t)t46) gm_trap_slice(t53, t54, t46, gm_src3d0v42kavhv7, 857, 13);
                            uint64_t t55 = ((uintptr_t)t52) - (uintptr_t)t47;
                            gm_b16_8 t56;
                            GM_ST(void *, (uint8_t *)&t56, (void *)(((uint8_t *)t45 + (uintptr_t)t47 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(t55));
                            gm_b16_8 t57 = gm_l1;
                            gm_f_copy_from_f7j6p05(t56, t57);
                            uint64_t t58 = gm_l7;
                            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t r60; bool o61 = __builtin_add_overflow(t58, t59, &r60);
                            if (o61) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 858, 13);
                            uint64_t t62 = r60;
                            gm_l7 = t62;
                        }
                        void * t63 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t65 = gm_l7;
                        uint64_t t66 = gm_l7;
                        void * t67 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t69 = gm_l10;
                        uint64_t t70 = GM_LD(uint64_t, ((((uint8_t *)t67) + (uintptr_t)t69 * 16) + 8));
                        uint64_t r71; bool o72 = __builtin_add_overflow(t66, t70, &r71);
                        if (o72) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 860, 17);
                        uint64_t t73 = r71;
                        uint64_t t74 = (uintptr_t)t65;
                        uint64_t t75 = (uintptr_t)t73;
                        if (t74 > t75 || t75 > (uintptr_t)t64) gm_trap_slice(t74, t75, t64, gm_src3d0v42kavhv7, 860, 9);
                        uint64_t t76 = ((uintptr_t)t73) - (uintptr_t)t65;
                        gm_b16_8 t77;
                        GM_ST(void *, (uint8_t *)&t77, (void *)(((uint8_t *)t63 + (uintptr_t)t65 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(t76));
                        void * t78 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t80 = gm_l10;
                        gm_b16_8 t81 = GM_LD(gm_b16_8, (((uint8_t *)t78) + (uintptr_t)t80 * 16));
                        gm_f_copy_from_f7j6p05(t77, t81);
                        uint64_t t82 = gm_l7;
                        void * t83 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t85 = gm_l10;
                        uint64_t t86 = GM_LD(uint64_t, ((((uint8_t *)t83) + (uintptr_t)t85 * 16) + 8));
                        uint64_t r87; bool o88 = __builtin_add_overflow(t82, t86, &r87);
                        if (o88) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 861, 9);
                        uint64_t t89 = r87;
                        gm_l7 = t89;
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_src3d0v42kavhv7, 855, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t90 = gm_l9;
            uint64_t r91; bool o92 = __builtin_add_overflow(t90, ((uint64_t)1ULL), &r91);
            uint64_t t93 = r91;
            gm_l9 = t93;
        }
    }
gm_lb6:;
    gm_b16_8 t94 = gm_l6;
    F.ret = t94;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_left_shift_77i68r4(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_left_shift_77i68r4 F;
    void * gm_l0; /* a */
    uint32_t gm_l1; /* k */
    uint64_t gm_l3; /* end */
    uint64_t gm_l4; /* p */
    uint64_t gm_l5; /* n */
    uint64_t gm_l6; /* r */
    uint64_t gm_l7; /* quo */
    uint64_t gm_l8; /* quo */
    uint64_t gm_l9; /* start */
    uint64_t gm_l10; /* keep */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* i */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 763u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = ((uint64_t)832ULL);
    gm_l4 = ((uint64_t)0ULL);
    gm_l5 = ((uint64_t)0ULL);
    void * t18 = gm_l0;
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)t18) + 800));
    gm_l6 = t19;
    {
        for (;;) {
            uint64_t t20 = gm_l6;
            uint8_t t21 = (t20 > ((uint64_t)0ULL));
            if (!t21) {
                goto gm_lb1;
            }
            {
                uint64_t t22 = gm_l6;
                uint64_t r23; bool o24 = __builtin_sub_overflow(t22, ((uint64_t)1ULL), &r23);
                if (o24) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 532, 9);
                uint64_t t25 = r23;
                gm_l6 = t25;
                uint64_t t26 = gm_l5;
                void * t27 = gm_l0;
                uint64_t t28 = gm_l6;
                if ((uintptr_t)t28 >= (uintptr_t)(((uint64_t)800ULL))) gm_trap_index((uintptr_t)t28, ((uint64_t)800ULL), gm_src3d0v42kavhv7, 533, 18);
                uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)t27) + (uintptr_t)t28 * 1));
                uint64_t t30 = (uint64_t)t29;
                uint32_t t31 = gm_l1;
                unsigned __int128 n32 = (unsigned __int128)t31;
                if (n32 >= 64) gm_trap_shift((uint64_t)n32, "u64", gm_src3d0v42kavhv7, 533, 14);
                uint64_t r33 = (uint64_t)((uint64_t)t30 << (int)n32);
                bool o34 = (uint64_t)(r33 >> (int)n32) != t30;
                if (o34) gm_trap("integer overflow in `<<`", gm_src3d0v42kavhv7, 533, 14);
                uint64_t t35 = r33;
                uint64_t r36; bool o37 = __builtin_add_overflow(t26, t35, &r36);
                if (o37) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 533, 9);
                uint64_t t38 = r36;
                gm_l5 = t38;
                uint64_t t39 = gm_l5;
                if (((uint64_t)10ULL) == 0) gm_trap("division by zero", gm_src3d0v42kavhv7, 534, 16);
                uint64_t t40 = (uint64_t)(t39 / ((uint64_t)10ULL));
                gm_l7 = t40;
                uint64_t t41 = gm_l3;
                uint64_t r42; bool o43 = __builtin_sub_overflow(t41, ((uint64_t)1ULL), &r42);
                if (o43) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 535, 17);
                uint64_t t44 = r42;
                uint64_t t45 = gm_l4;
                uint64_t r46; bool o47 = __builtin_sub_overflow(t44, t45, &r46);
                if (o47) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 535, 17);
                uint64_t t48 = r46;
                if ((uintptr_t)t48 >= (uintptr_t)(((uint64_t)832ULL))) gm_trap_index((uintptr_t)t48, ((uint64_t)832ULL), gm_src3d0v42kavhv7, 535, 9);
                uint64_t t49 = gm_l5;
                uint64_t t50 = gm_l7;
                uint64_t r51; bool o52 = __builtin_mul_overflow(((uint64_t)10ULL), t50, &r51);
                if (o52) gm_trap("integer overflow in `*`", gm_src3d0v42kavhv7, 535, 37);
                uint64_t t53 = r51;
                uint64_t r54; bool o55 = __builtin_sub_overflow(t49, t53, &r54);
                if (o55) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 535, 33);
                uint64_t t56 = r54;
                if (!((uint64_t)(t56) <= 255ULL)) gm_trap("integer conversion out of range", gm_src3d0v42kavhv7, 535, 32);
                uint8_t t57 = (uint8_t)t56;
                GM_ST(uint8_t, (((uint8_t *)&F.l2) + (uintptr_t)t48 * 1), t57);
                uint64_t t58 = gm_l4;
                uint64_t r59; bool o60 = __builtin_add_overflow(t58, ((uint64_t)1ULL), &r59);
                if (o60) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 536, 9);
                uint64_t t61 = r59;
                gm_l4 = t61;
                uint64_t t62 = gm_l7;
                gm_l5 = t62;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        for (;;) {
            uint64_t t63 = gm_l5;
            uint8_t t64 = (t63 > ((uint64_t)0ULL));
            if (!t64) {
                goto gm_lb4;
            }
            {
                uint64_t t65 = gm_l5;
                if (((uint64_t)10ULL) == 0) gm_trap("division by zero", gm_src3d0v42kavhv7, 540, 16);
                uint64_t t66 = (uint64_t)(t65 / ((uint64_t)10ULL));
                gm_l8 = t66;
                uint64_t t67 = gm_l3;
                uint64_t r68; bool o69 = __builtin_sub_overflow(t67, ((uint64_t)1ULL), &r68);
                if (o69) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 541, 17);
                uint64_t t70 = r68;
                uint64_t t71 = gm_l4;
                uint64_t r72; bool o73 = __builtin_sub_overflow(t70, t71, &r72);
                if (o73) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 541, 17);
                uint64_t t74 = r72;
                if ((uintptr_t)t74 >= (uintptr_t)(((uint64_t)832ULL))) gm_trap_index((uintptr_t)t74, ((uint64_t)832ULL), gm_src3d0v42kavhv7, 541, 9);
                uint64_t t75 = gm_l5;
                uint64_t t76 = gm_l8;
                uint64_t r77; bool o78 = __builtin_mul_overflow(((uint64_t)10ULL), t76, &r77);
                if (o78) gm_trap("integer overflow in `*`", gm_src3d0v42kavhv7, 541, 37);
                uint64_t t79 = r77;
                uint64_t r80; bool o81 = __builtin_sub_overflow(t75, t79, &r80);
                if (o81) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 541, 33);
                uint64_t t82 = r80;
                if (!((uint64_t)(t82) <= 255ULL)) gm_trap("integer conversion out of range", gm_src3d0v42kavhv7, 541, 32);
                uint8_t t83 = (uint8_t)t82;
                GM_ST(uint8_t, (((uint8_t *)&F.l2) + (uintptr_t)t74 * 1), t83);
                uint64_t t84 = gm_l4;
                uint64_t r85; bool o86 = __builtin_add_overflow(t84, ((uint64_t)1ULL), &r85);
                if (o86) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 542, 9);
                uint64_t t87 = r85;
                gm_l4 = t87;
                uint64_t t88 = gm_l8;
                gm_l5 = t88;
            }
gm_lb6:;
        }
    }
gm_lb4:;
    uint64_t t89 = gm_l3;
    uint64_t t90 = gm_l4;
    uint64_t r91; bool o92 = __builtin_sub_overflow(t89, t90, &r91);
    if (o92) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 545, 14);
    uint64_t t93 = r91;
    gm_l9 = t93;
    uint64_t t94 = gm_l4;
    uint8_t t95 = (t94 > ((uint64_t)800ULL));
    if (t95) {
        gm_l10 = ((uint64_t)800ULL);
    } else {
        uint64_t t96 = gm_l4;
        gm_l10 = t96;
    }
    gm_l12 = ((uint64_t)0ULL);
    uint64_t t97 = gm_l10;
    gm_l11 = t97;
    {
        for (;;) {
            uint64_t t98 = gm_l12;
            uint64_t t99 = gm_l11;
            uint8_t t100 = (t98 < t99);
            if (!t100) {
                goto gm_lb7;
            }
            {
                {
                    {
                        uint64_t t101 = gm_l12;
                        gm_l13 = t101;
                        void * t102 = gm_l0;
                        uint64_t t103 = gm_l13;
                        if ((uintptr_t)t103 >= (uintptr_t)(((uint64_t)800ULL))) gm_trap_index((uintptr_t)t103, ((uint64_t)800ULL), gm_src3d0v42kavhv7, 547, 24);
                        uint64_t t104 = gm_l9;
                        uint64_t t105 = gm_l13;
                        uint64_t r106; bool o107 = __builtin_add_overflow(t104, t105, &r106);
                        if (o107) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 547, 41);
                        uint64_t t108 = r106;
                        if ((uintptr_t)t108 >= (uintptr_t)(((uint64_t)832ULL))) gm_trap_index((uintptr_t)t108, ((uint64_t)832ULL), gm_src3d0v42kavhv7, 547, 33);
                        uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + (uintptr_t)t108 * 1));
                        GM_ST(uint8_t, (((uint8_t *)t102) + (uintptr_t)t103 * 1), t109);
                        goto gm_lb10;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_src3d0v42kavhv7, 547, 5);
                }
gm_lb10:;
            }
gm_lb9:;
            uint64_t t110 = gm_l12;
            uint64_t r111; bool o112 = __builtin_add_overflow(t110, ((uint64_t)1ULL), &r111);
            uint64_t t113 = r111;
            gm_l12 = t113;
        }
    }
gm_lb7:;
    uint64_t t114 = gm_l10;
    gm_l15 = t114;
    uint64_t t115 = gm_l4;
    gm_l14 = t115;
    {
        for (;;) {
            uint64_t t116 = gm_l15;
            uint64_t t117 = gm_l14;
            uint8_t t118 = (t116 < t117);
            if (!t118) {
                goto gm_lb12;
            }
            {
                {
                    {
                        uint64_t t119 = gm_l15;
                        gm_l16 = t119;
                        uint64_t t120 = gm_l9;
                        uint64_t t121 = gm_l16;
                        uint64_t r122; bool o123 = __builtin_add_overflow(t120, t121, &r122);
                        if (o123) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 549, 20);
                        uint64_t t124 = r122;
                        if ((uintptr_t)t124 >= (uintptr_t)(((uint64_t)832ULL))) gm_trap_index((uintptr_t)t124, ((uint64_t)832ULL), gm_src3d0v42kavhv7, 549, 12);
                        uint8_t t125 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + (uintptr_t)t124 * 1));
                        uint8_t t126 = (!(t125 == ((uint8_t)0ULL)));
                        if (t126) {
                            void * t127 = gm_l0;
                            GM_ST(uint8_t, (((uint8_t *)t127) + 816), ((uint8_t)1ULL));
                        }
                        goto gm_lb15;
                    }
gm_lb16:;
                    gm_trap("no match arm matched the scrutinee", gm_src3d0v42kavhv7, 548, 5);
                }
gm_lb15:;
            }
gm_lb14:;
            uint64_t t128 = gm_l15;
            uint64_t r129; bool o130 = __builtin_add_overflow(t128, ((uint64_t)1ULL), &r129);
            uint64_t t131 = r129;
            gm_l15 = t131;
        }
    }
gm_lb12:;
    void * t132 = gm_l0;
    void * t133 = gm_l0;
    int64_t t134 = GM_LD(int64_t, (((uint8_t *)t133) + 808));
    uint64_t t135 = gm_l4;
    if (!((uint64_t)(t135) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src3d0v42kavhv7, 551, 13);
    int64_t t136 = (int64_t)t135;
    void * t137 = gm_l0;
    uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)t137) + 800));
    if (!((uint64_t)(t138) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src3d0v42kavhv7, 551, 25);
    int64_t t139 = (int64_t)t138;
    int64_t r140; bool o141 = __builtin_sub_overflow(t136, t139, &r140);
    if (o141) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 551, 13);
    int64_t t142 = r140;
    int64_t r143; bool o144 = __builtin_add_overflow(t134, t142, &r143);
    if (o144) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 551, 5);
    int64_t t145 = r143;
    GM_ST(int64_t, (((uint8_t *)t132) + 808), t145);
    void * t146 = gm_l0;
    uint64_t t147 = gm_l10;
    GM_ST(uint64_t, (((uint8_t *)t146) + 800), t147);
    void * t148 = gm_l0;
    gm_f_trim_decimal_56e5p3i(t148);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lines_9uns0k2 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* end */
    uint64_t gm_l3; /* line_end */
    GM_STACK_CHECK(&F, 287u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l1;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                gm_l2 = t13;
                {
                    for (;;) {
                        uint64_t t14 = gm_l2;
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t16 = (t14 < t15);
                        if (!t16) {
                            goto gm_lb4;
                        }
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t19 = gm_l2;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                        uint8_t t21 = (!(t20 == ((uint8_t)10ULL)));
                        if (!t21) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 253, 52);
                            uint64_t t25 = r23;
                            gm_l2 = t25;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t26 = gm_l2;
                gm_l3 = t26;
                {
                    {
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = gm_l1;
                        uint8_t t29 = (t27 > t28);
                        if (!t29) {
                            goto gm_lb8;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_sub_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 35);
                        uint64_t t35 = r33;
                        if ((uintptr_t)t35 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t35, t31, gm_src3d0v42kavhv7, 255, 33);
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t35 * 1));
                        uint8_t t37 = ((t36 == ((uint8_t)13ULL)));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        uint64_t t38 = gm_l3;
                        uint64_t r39; bool o40 = __builtin_sub_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 59);
                        uint64_t t41 = r39;
                        gm_l3 = t41;
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t44 = gm_l1;
                uint64_t t45 = gm_l3;
                uint64_t t46 = (uintptr_t)t44;
                uint64_t t47 = (uintptr_t)t45;
                if (t46 > t47 || t47 > (uintptr_t)t43) gm_trap_slice(t46, t47, t43, gm_src3d0v42kavhv7, 256, 15);
                uint64_t t48 = ((uintptr_t)t45) - (uintptr_t)t44;
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t42 + (uintptr_t)t44 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
                gm_node *pn50 = gm_find(cx, 993381376);
                if (!pn50) gm_trap("no handler installed for effect `Yield`", gm_src3d0v42kavhv7, 256, 9);
                gm_b0_1 t51;
                t51 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))pn50->clauses[0])(pn50->env, pn50->hctx, pn50, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t52 = gm_l2;
                uint64_t r53; bool o54 = __builtin_add_overflow(t52, ((uint64_t)1ULL), &r53);
                if (o54) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 257, 17);
                uint64_t t55 = r53;
                gm_l1 = t55;
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_s025qou(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lines_9uns0k2 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* end */
    uint64_t gm_l3; /* line_end */
    GM_STACK_CHECK(&F, 287u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l1;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                gm_l2 = t13;
                {
                    for (;;) {
                        uint64_t t14 = gm_l2;
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t16 = (t14 < t15);
                        if (!t16) {
                            goto gm_lb4;
                        }
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t19 = gm_l2;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                        uint8_t t21 = (!(t20 == ((uint8_t)10ULL)));
                        if (!t21) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 253, 52);
                            uint64_t t25 = r23;
                            gm_l2 = t25;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t26 = gm_l2;
                gm_l3 = t26;
                {
                    {
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = gm_l1;
                        uint8_t t29 = (t27 > t28);
                        if (!t29) {
                            goto gm_lb8;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_sub_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 35);
                        uint64_t t35 = r33;
                        if ((uintptr_t)t35 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t35, t31, gm_src3d0v42kavhv7, 255, 33);
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t35 * 1));
                        uint8_t t37 = ((t36 == ((uint8_t)13ULL)));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        uint64_t t38 = gm_l3;
                        uint64_t r39; bool o40 = __builtin_sub_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 59);
                        uint64_t t41 = r39;
                        gm_l3 = t41;
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t44 = gm_l1;
                uint64_t t45 = gm_l3;
                uint64_t t46 = (uintptr_t)t44;
                uint64_t t47 = (uintptr_t)t45;
                if (t46 > t47 || t47 > (uintptr_t)t43) gm_trap_slice(t46, t47, t43, gm_src3d0v42kavhv7, 256, 15);
                uint64_t t48 = ((uintptr_t)t45) - (uintptr_t)t44;
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t42 + (uintptr_t)t44 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
                gm_b0_1 t50 = gm_f_for_body_t2jmto9(cx->env, cx->hctx, cx, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t51 = gm_l2;
                uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                if (o53) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 257, 17);
                uint64_t t54 = r52;
                gm_l1 = t54;
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_s0g5ifv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lines_9uns0k2 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* end */
    uint64_t gm_l3; /* line_end */
    GM_STACK_CHECK(&F, 287u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l1;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                gm_l2 = t13;
                {
                    for (;;) {
                        uint64_t t14 = gm_l2;
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t16 = (t14 < t15);
                        if (!t16) {
                            goto gm_lb4;
                        }
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t19 = gm_l2;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                        uint8_t t21 = (!(t20 == ((uint8_t)10ULL)));
                        if (!t21) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 253, 52);
                            uint64_t t25 = r23;
                            gm_l2 = t25;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t26 = gm_l2;
                gm_l3 = t26;
                {
                    {
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = gm_l1;
                        uint8_t t29 = (t27 > t28);
                        if (!t29) {
                            goto gm_lb8;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_sub_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 35);
                        uint64_t t35 = r33;
                        if ((uintptr_t)t35 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t35, t31, gm_src3d0v42kavhv7, 255, 33);
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t35 * 1));
                        uint8_t t37 = ((t36 == ((uint8_t)13ULL)));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        uint64_t t38 = gm_l3;
                        uint64_t r39; bool o40 = __builtin_sub_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 59);
                        uint64_t t41 = r39;
                        gm_l3 = t41;
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t44 = gm_l1;
                uint64_t t45 = gm_l3;
                uint64_t t46 = (uintptr_t)t44;
                uint64_t t47 = (uintptr_t)t45;
                if (t46 > t47 || t47 > (uintptr_t)t43) gm_trap_slice(t46, t47, t43, gm_src3d0v42kavhv7, 256, 15);
                uint64_t t48 = ((uintptr_t)t45) - (uintptr_t)t44;
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t42 + (uintptr_t)t44 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
                gm_b0_1 t50 = gm_f_for_body_udhhmq1(cx->env, cx->hctx, cx, t49);
                uint64_t t51 = gm_l2;
                uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                if (o53) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 257, 17);
                uint64_t t54 = r52;
                gm_l1 = t54;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_s1a2ss9(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lines_9uns0k2 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* end */
    uint64_t gm_l3; /* line_end */
    GM_STACK_CHECK(&F, 287u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l1;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                gm_l2 = t13;
                {
                    for (;;) {
                        uint64_t t14 = gm_l2;
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t16 = (t14 < t15);
                        if (!t16) {
                            goto gm_lb4;
                        }
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t19 = gm_l2;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                        uint8_t t21 = (!(t20 == ((uint8_t)10ULL)));
                        if (!t21) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 253, 52);
                            uint64_t t25 = r23;
                            gm_l2 = t25;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t26 = gm_l2;
                gm_l3 = t26;
                {
                    {
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = gm_l1;
                        uint8_t t29 = (t27 > t28);
                        if (!t29) {
                            goto gm_lb8;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_sub_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 35);
                        uint64_t t35 = r33;
                        if ((uintptr_t)t35 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t35, t31, gm_src3d0v42kavhv7, 255, 33);
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t35 * 1));
                        uint8_t t37 = ((t36 == ((uint8_t)13ULL)));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        uint64_t t38 = gm_l3;
                        uint64_t r39; bool o40 = __builtin_sub_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 59);
                        uint64_t t41 = r39;
                        gm_l3 = t41;
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t44 = gm_l1;
                uint64_t t45 = gm_l3;
                uint64_t t46 = (uintptr_t)t44;
                uint64_t t47 = (uintptr_t)t45;
                if (t46 > t47 || t47 > (uintptr_t)t43) gm_trap_slice(t46, t47, t43, gm_src3d0v42kavhv7, 256, 15);
                uint64_t t48 = ((uintptr_t)t45) - (uintptr_t)t44;
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t42 + (uintptr_t)t44 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
                gm_b0_1 t50 = gm_f_for_body_5dbk4lt(cx->env, cx->hctx, cx, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t51 = gm_l2;
                uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                if (o53) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 257, 17);
                uint64_t t54 = r52;
                gm_l1 = t54;
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_s2j464v(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lines_9uns0k2 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* end */
    uint64_t gm_l3; /* line_end */
    GM_STACK_CHECK(&F, 287u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l1;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                gm_l2 = t13;
                {
                    for (;;) {
                        uint64_t t14 = gm_l2;
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t16 = (t14 < t15);
                        if (!t16) {
                            goto gm_lb4;
                        }
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t19 = gm_l2;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                        uint8_t t21 = (!(t20 == ((uint8_t)10ULL)));
                        if (!t21) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 253, 52);
                            uint64_t t25 = r23;
                            gm_l2 = t25;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t26 = gm_l2;
                gm_l3 = t26;
                {
                    {
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = gm_l1;
                        uint8_t t29 = (t27 > t28);
                        if (!t29) {
                            goto gm_lb8;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_sub_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 35);
                        uint64_t t35 = r33;
                        if ((uintptr_t)t35 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t35, t31, gm_src3d0v42kavhv7, 255, 33);
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t35 * 1));
                        uint8_t t37 = ((t36 == ((uint8_t)13ULL)));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        uint64_t t38 = gm_l3;
                        uint64_t r39; bool o40 = __builtin_sub_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 59);
                        uint64_t t41 = r39;
                        gm_l3 = t41;
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t44 = gm_l1;
                uint64_t t45 = gm_l3;
                uint64_t t46 = (uintptr_t)t44;
                uint64_t t47 = (uintptr_t)t45;
                if (t46 > t47 || t47 > (uintptr_t)t43) gm_trap_slice(t46, t47, t43, gm_src3d0v42kavhv7, 256, 15);
                uint64_t t48 = ((uintptr_t)t45) - (uintptr_t)t44;
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t42 + (uintptr_t)t44 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
                gm_b0_1 t50 = gm_f_for_body_vgkso8j(cx->env, cx->hctx, cx, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t51 = gm_l2;
                uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                if (o53) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 257, 17);
                uint64_t t54 = r52;
                gm_l1 = t54;
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_s30klli(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lines_9uns0k2 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* end */
    uint64_t gm_l3; /* line_end */
    GM_STACK_CHECK(&F, 287u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l1;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                gm_l2 = t13;
                {
                    for (;;) {
                        uint64_t t14 = gm_l2;
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t16 = (t14 < t15);
                        if (!t16) {
                            goto gm_lb4;
                        }
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t19 = gm_l2;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                        uint8_t t21 = (!(t20 == ((uint8_t)10ULL)));
                        if (!t21) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 253, 52);
                            uint64_t t25 = r23;
                            gm_l2 = t25;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t26 = gm_l2;
                gm_l3 = t26;
                {
                    {
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = gm_l1;
                        uint8_t t29 = (t27 > t28);
                        if (!t29) {
                            goto gm_lb8;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_sub_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 35);
                        uint64_t t35 = r33;
                        if ((uintptr_t)t35 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t35, t31, gm_src3d0v42kavhv7, 255, 33);
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t35 * 1));
                        uint8_t t37 = ((t36 == ((uint8_t)13ULL)));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        uint64_t t38 = gm_l3;
                        uint64_t r39; bool o40 = __builtin_sub_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 59);
                        uint64_t t41 = r39;
                        gm_l3 = t41;
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t44 = gm_l1;
                uint64_t t45 = gm_l3;
                uint64_t t46 = (uintptr_t)t44;
                uint64_t t47 = (uintptr_t)t45;
                if (t46 > t47 || t47 > (uintptr_t)t43) gm_trap_slice(t46, t47, t43, gm_src3d0v42kavhv7, 256, 15);
                uint64_t t48 = ((uintptr_t)t45) - (uintptr_t)t44;
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t42 + (uintptr_t)t44 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
                gm_b0_1 t50 = gm_f_for_body_3400t3p(cx->env, cx->hctx, cx, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t51 = gm_l2;
                uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                if (o53) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 257, 17);
                uint64_t t54 = r52;
                gm_l1 = t54;
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_s6c8nso(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lines_9uns0k2 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* end */
    uint64_t gm_l3; /* line_end */
    GM_STACK_CHECK(&F, 287u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l1;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                gm_l2 = t13;
                {
                    for (;;) {
                        uint64_t t14 = gm_l2;
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t16 = (t14 < t15);
                        if (!t16) {
                            goto gm_lb4;
                        }
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t19 = gm_l2;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                        uint8_t t21 = (!(t20 == ((uint8_t)10ULL)));
                        if (!t21) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 253, 52);
                            uint64_t t25 = r23;
                            gm_l2 = t25;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t26 = gm_l2;
                gm_l3 = t26;
                {
                    {
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = gm_l1;
                        uint8_t t29 = (t27 > t28);
                        if (!t29) {
                            goto gm_lb8;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_sub_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 35);
                        uint64_t t35 = r33;
                        if ((uintptr_t)t35 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t35, t31, gm_src3d0v42kavhv7, 255, 33);
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t35 * 1));
                        uint8_t t37 = ((t36 == ((uint8_t)13ULL)));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        uint64_t t38 = gm_l3;
                        uint64_t r39; bool o40 = __builtin_sub_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 59);
                        uint64_t t41 = r39;
                        gm_l3 = t41;
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t44 = gm_l1;
                uint64_t t45 = gm_l3;
                uint64_t t46 = (uintptr_t)t44;
                uint64_t t47 = (uintptr_t)t45;
                if (t46 > t47 || t47 > (uintptr_t)t43) gm_trap_slice(t46, t47, t43, gm_src3d0v42kavhv7, 256, 15);
                uint64_t t48 = ((uintptr_t)t45) - (uintptr_t)t44;
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t42 + (uintptr_t)t44 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
                gm_b0_1 t50 = gm_f_for_body_upl7eqb(cx->env, cx->hctx, cx, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t51 = gm_l2;
                uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                if (o53) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 257, 17);
                uint64_t t54 = r52;
                gm_l1 = t54;
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_s8gann4(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lines_9uns0k2 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* end */
    uint64_t gm_l3; /* line_end */
    GM_STACK_CHECK(&F, 287u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l1;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                gm_l2 = t13;
                {
                    for (;;) {
                        uint64_t t14 = gm_l2;
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t16 = (t14 < t15);
                        if (!t16) {
                            goto gm_lb4;
                        }
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t19 = gm_l2;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                        uint8_t t21 = (!(t20 == ((uint8_t)10ULL)));
                        if (!t21) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 253, 52);
                            uint64_t t25 = r23;
                            gm_l2 = t25;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t26 = gm_l2;
                gm_l3 = t26;
                {
                    {
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = gm_l1;
                        uint8_t t29 = (t27 > t28);
                        if (!t29) {
                            goto gm_lb8;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_sub_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 35);
                        uint64_t t35 = r33;
                        if ((uintptr_t)t35 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t35, t31, gm_src3d0v42kavhv7, 255, 33);
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t35 * 1));
                        uint8_t t37 = ((t36 == ((uint8_t)13ULL)));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        uint64_t t38 = gm_l3;
                        uint64_t r39; bool o40 = __builtin_sub_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 59);
                        uint64_t t41 = r39;
                        gm_l3 = t41;
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t44 = gm_l1;
                uint64_t t45 = gm_l3;
                uint64_t t46 = (uintptr_t)t44;
                uint64_t t47 = (uintptr_t)t45;
                if (t46 > t47 || t47 > (uintptr_t)t43) gm_trap_slice(t46, t47, t43, gm_src3d0v42kavhv7, 256, 15);
                uint64_t t48 = ((uintptr_t)t45) - (uintptr_t)t44;
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t42 + (uintptr_t)t44 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
                gm_b0_1 t50 = gm_f_for_body_ekh6vri(cx->env, cx->hctx, cx, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t51 = gm_l2;
                uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                if (o53) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 257, 17);
                uint64_t t54 = r52;
                gm_l1 = t54;
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sa157kc(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lines_9uns0k2 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* end */
    uint64_t gm_l3; /* line_end */
    GM_STACK_CHECK(&F, 287u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l1;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                gm_l2 = t13;
                {
                    for (;;) {
                        uint64_t t14 = gm_l2;
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t16 = (t14 < t15);
                        if (!t16) {
                            goto gm_lb4;
                        }
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t19 = gm_l2;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                        uint8_t t21 = (!(t20 == ((uint8_t)10ULL)));
                        if (!t21) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 253, 52);
                            uint64_t t25 = r23;
                            gm_l2 = t25;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t26 = gm_l2;
                gm_l3 = t26;
                {
                    {
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = gm_l1;
                        uint8_t t29 = (t27 > t28);
                        if (!t29) {
                            goto gm_lb8;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_sub_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 35);
                        uint64_t t35 = r33;
                        if ((uintptr_t)t35 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t35, t31, gm_src3d0v42kavhv7, 255, 33);
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t35 * 1));
                        uint8_t t37 = ((t36 == ((uint8_t)13ULL)));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        uint64_t t38 = gm_l3;
                        uint64_t r39; bool o40 = __builtin_sub_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 59);
                        uint64_t t41 = r39;
                        gm_l3 = t41;
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t44 = gm_l1;
                uint64_t t45 = gm_l3;
                uint64_t t46 = (uintptr_t)t44;
                uint64_t t47 = (uintptr_t)t45;
                if (t46 > t47 || t47 > (uintptr_t)t43) gm_trap_slice(t46, t47, t43, gm_src3d0v42kavhv7, 256, 15);
                uint64_t t48 = ((uintptr_t)t45) - (uintptr_t)t44;
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t42 + (uintptr_t)t44 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
                gm_b0_1 t50 = gm_f_for_body_fe8qj55(cx->env, cx->hctx, cx, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t51 = gm_l2;
                uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                if (o53) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 257, 17);
                uint64_t t54 = r52;
                gm_l1 = t54;
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sbt66tu(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lines_9uns0k2 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* end */
    uint64_t gm_l3; /* line_end */
    GM_STACK_CHECK(&F, 287u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l1;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                gm_l2 = t13;
                {
                    for (;;) {
                        uint64_t t14 = gm_l2;
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t16 = (t14 < t15);
                        if (!t16) {
                            goto gm_lb4;
                        }
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t19 = gm_l2;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                        uint8_t t21 = (!(t20 == ((uint8_t)10ULL)));
                        if (!t21) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 253, 52);
                            uint64_t t25 = r23;
                            gm_l2 = t25;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t26 = gm_l2;
                gm_l3 = t26;
                {
                    {
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = gm_l1;
                        uint8_t t29 = (t27 > t28);
                        if (!t29) {
                            goto gm_lb8;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_sub_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 35);
                        uint64_t t35 = r33;
                        if ((uintptr_t)t35 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t35, t31, gm_src3d0v42kavhv7, 255, 33);
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t35 * 1));
                        uint8_t t37 = ((t36 == ((uint8_t)13ULL)));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        uint64_t t38 = gm_l3;
                        uint64_t r39; bool o40 = __builtin_sub_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 59);
                        uint64_t t41 = r39;
                        gm_l3 = t41;
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t44 = gm_l1;
                uint64_t t45 = gm_l3;
                uint64_t t46 = (uintptr_t)t44;
                uint64_t t47 = (uintptr_t)t45;
                if (t46 > t47 || t47 > (uintptr_t)t43) gm_trap_slice(t46, t47, t43, gm_src3d0v42kavhv7, 256, 15);
                uint64_t t48 = ((uintptr_t)t45) - (uintptr_t)t44;
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t42 + (uintptr_t)t44 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
                gm_b0_1 t50 = gm_f_for_body_kt2btqp(cx->env, cx->hctx, cx, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t51 = gm_l2;
                uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                if (o53) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 257, 17);
                uint64_t t54 = r52;
                gm_l1 = t54;
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sersjf1(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lines_9uns0k2 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* end */
    uint64_t gm_l3; /* line_end */
    GM_STACK_CHECK(&F, 287u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l1;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                gm_l2 = t13;
                {
                    for (;;) {
                        uint64_t t14 = gm_l2;
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t16 = (t14 < t15);
                        if (!t16) {
                            goto gm_lb4;
                        }
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t19 = gm_l2;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                        uint8_t t21 = (!(t20 == ((uint8_t)10ULL)));
                        if (!t21) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 253, 52);
                            uint64_t t25 = r23;
                            gm_l2 = t25;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t26 = gm_l2;
                gm_l3 = t26;
                {
                    {
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = gm_l1;
                        uint8_t t29 = (t27 > t28);
                        if (!t29) {
                            goto gm_lb8;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_sub_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 35);
                        uint64_t t35 = r33;
                        if ((uintptr_t)t35 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t35, t31, gm_src3d0v42kavhv7, 255, 33);
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t35 * 1));
                        uint8_t t37 = ((t36 == ((uint8_t)13ULL)));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        uint64_t t38 = gm_l3;
                        uint64_t r39; bool o40 = __builtin_sub_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 59);
                        uint64_t t41 = r39;
                        gm_l3 = t41;
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t44 = gm_l1;
                uint64_t t45 = gm_l3;
                uint64_t t46 = (uintptr_t)t44;
                uint64_t t47 = (uintptr_t)t45;
                if (t46 > t47 || t47 > (uintptr_t)t43) gm_trap_slice(t46, t47, t43, gm_src3d0v42kavhv7, 256, 15);
                uint64_t t48 = ((uintptr_t)t45) - (uintptr_t)t44;
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t42 + (uintptr_t)t44 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
                gm_b0_1 t50 = gm_f_for_body_ig27ig2(cx->env, cx->hctx, cx, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t51 = gm_l2;
                uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                if (o53) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 257, 17);
                uint64_t t54 = r52;
                gm_l1 = t54;
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sfohpq4(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lines_9uns0k2 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* end */
    uint64_t gm_l3; /* line_end */
    GM_STACK_CHECK(&F, 287u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l1;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                gm_l2 = t13;
                {
                    for (;;) {
                        uint64_t t14 = gm_l2;
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t16 = (t14 < t15);
                        if (!t16) {
                            goto gm_lb4;
                        }
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t19 = gm_l2;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                        uint8_t t21 = (!(t20 == ((uint8_t)10ULL)));
                        if (!t21) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 253, 52);
                            uint64_t t25 = r23;
                            gm_l2 = t25;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t26 = gm_l2;
                gm_l3 = t26;
                {
                    {
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = gm_l1;
                        uint8_t t29 = (t27 > t28);
                        if (!t29) {
                            goto gm_lb8;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_sub_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 35);
                        uint64_t t35 = r33;
                        if ((uintptr_t)t35 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t35, t31, gm_src3d0v42kavhv7, 255, 33);
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t35 * 1));
                        uint8_t t37 = ((t36 == ((uint8_t)13ULL)));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        uint64_t t38 = gm_l3;
                        uint64_t r39; bool o40 = __builtin_sub_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 59);
                        uint64_t t41 = r39;
                        gm_l3 = t41;
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t44 = gm_l1;
                uint64_t t45 = gm_l3;
                uint64_t t46 = (uintptr_t)t44;
                uint64_t t47 = (uintptr_t)t45;
                if (t46 > t47 || t47 > (uintptr_t)t43) gm_trap_slice(t46, t47, t43, gm_src3d0v42kavhv7, 256, 15);
                uint64_t t48 = ((uintptr_t)t45) - (uintptr_t)t44;
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t42 + (uintptr_t)t44 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
                gm_b0_1 t50 = gm_f_for_body_keqa9hq(cx->env, cx->hctx, cx, t49);
                uint64_t t51 = gm_l2;
                uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                if (o53) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 257, 17);
                uint64_t t54 = r52;
                gm_l1 = t54;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_shc1gfd(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lines_9uns0k2 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* end */
    uint64_t gm_l3; /* line_end */
    GM_STACK_CHECK(&F, 287u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l1;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                gm_l2 = t13;
                {
                    for (;;) {
                        uint64_t t14 = gm_l2;
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t16 = (t14 < t15);
                        if (!t16) {
                            goto gm_lb4;
                        }
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t19 = gm_l2;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                        uint8_t t21 = (!(t20 == ((uint8_t)10ULL)));
                        if (!t21) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 253, 52);
                            uint64_t t25 = r23;
                            gm_l2 = t25;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t26 = gm_l2;
                gm_l3 = t26;
                {
                    {
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = gm_l1;
                        uint8_t t29 = (t27 > t28);
                        if (!t29) {
                            goto gm_lb8;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_sub_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 35);
                        uint64_t t35 = r33;
                        if ((uintptr_t)t35 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t35, t31, gm_src3d0v42kavhv7, 255, 33);
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t35 * 1));
                        uint8_t t37 = ((t36 == ((uint8_t)13ULL)));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        uint64_t t38 = gm_l3;
                        uint64_t r39; bool o40 = __builtin_sub_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 59);
                        uint64_t t41 = r39;
                        gm_l3 = t41;
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t44 = gm_l1;
                uint64_t t45 = gm_l3;
                uint64_t t46 = (uintptr_t)t44;
                uint64_t t47 = (uintptr_t)t45;
                if (t46 > t47 || t47 > (uintptr_t)t43) gm_trap_slice(t46, t47, t43, gm_src3d0v42kavhv7, 256, 15);
                uint64_t t48 = ((uintptr_t)t45) - (uintptr_t)t44;
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t42 + (uintptr_t)t44 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
                gm_b0_1 t50 = gm_f_for_body_m3jv2f1(cx->env, cx->hctx, cx, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t51 = gm_l2;
                uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                if (o53) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 257, 17);
                uint64_t t54 = r52;
                gm_l1 = t54;
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sjed3ce(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lines_9uns0k2 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* end */
    uint64_t gm_l3; /* line_end */
    GM_STACK_CHECK(&F, 287u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l1;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                gm_l2 = t13;
                {
                    for (;;) {
                        uint64_t t14 = gm_l2;
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t16 = (t14 < t15);
                        if (!t16) {
                            goto gm_lb4;
                        }
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t19 = gm_l2;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                        uint8_t t21 = (!(t20 == ((uint8_t)10ULL)));
                        if (!t21) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 253, 52);
                            uint64_t t25 = r23;
                            gm_l2 = t25;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t26 = gm_l2;
                gm_l3 = t26;
                {
                    {
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = gm_l1;
                        uint8_t t29 = (t27 > t28);
                        if (!t29) {
                            goto gm_lb8;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_sub_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 35);
                        uint64_t t35 = r33;
                        if ((uintptr_t)t35 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t35, t31, gm_src3d0v42kavhv7, 255, 33);
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t35 * 1));
                        uint8_t t37 = ((t36 == ((uint8_t)13ULL)));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        uint64_t t38 = gm_l3;
                        uint64_t r39; bool o40 = __builtin_sub_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 59);
                        uint64_t t41 = r39;
                        gm_l3 = t41;
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t44 = gm_l1;
                uint64_t t45 = gm_l3;
                uint64_t t46 = (uintptr_t)t44;
                uint64_t t47 = (uintptr_t)t45;
                if (t46 > t47 || t47 > (uintptr_t)t43) gm_trap_slice(t46, t47, t43, gm_src3d0v42kavhv7, 256, 15);
                uint64_t t48 = ((uintptr_t)t45) - (uintptr_t)t44;
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t42 + (uintptr_t)t44 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
                gm_b0_1 t50 = gm_f_for_body_hp43uj8(cx->env, cx->hctx, cx, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t51 = gm_l2;
                uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                if (o53) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 257, 17);
                uint64_t t54 = r52;
                gm_l1 = t54;
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_skf9uq5(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lines_9uns0k2 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* end */
    uint64_t gm_l3; /* line_end */
    GM_STACK_CHECK(&F, 287u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l1;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                gm_l2 = t13;
                {
                    for (;;) {
                        uint64_t t14 = gm_l2;
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t16 = (t14 < t15);
                        if (!t16) {
                            goto gm_lb4;
                        }
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t19 = gm_l2;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                        uint8_t t21 = (!(t20 == ((uint8_t)10ULL)));
                        if (!t21) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 253, 52);
                            uint64_t t25 = r23;
                            gm_l2 = t25;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t26 = gm_l2;
                gm_l3 = t26;
                {
                    {
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = gm_l1;
                        uint8_t t29 = (t27 > t28);
                        if (!t29) {
                            goto gm_lb8;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_sub_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 35);
                        uint64_t t35 = r33;
                        if ((uintptr_t)t35 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t35, t31, gm_src3d0v42kavhv7, 255, 33);
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t35 * 1));
                        uint8_t t37 = ((t36 == ((uint8_t)13ULL)));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        uint64_t t38 = gm_l3;
                        uint64_t r39; bool o40 = __builtin_sub_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 59);
                        uint64_t t41 = r39;
                        gm_l3 = t41;
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t44 = gm_l1;
                uint64_t t45 = gm_l3;
                uint64_t t46 = (uintptr_t)t44;
                uint64_t t47 = (uintptr_t)t45;
                if (t46 > t47 || t47 > (uintptr_t)t43) gm_trap_slice(t46, t47, t43, gm_src3d0v42kavhv7, 256, 15);
                uint64_t t48 = ((uintptr_t)t45) - (uintptr_t)t44;
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t42 + (uintptr_t)t44 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
                gm_b0_1 t50 = gm_f_for_body_0i5hnkq(cx->env, cx->hctx, cx, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t51 = gm_l2;
                uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                if (o53) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 257, 17);
                uint64_t t54 = r52;
                gm_l1 = t54;
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sn8tum4(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lines_9uns0k2 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* end */
    uint64_t gm_l3; /* line_end */
    GM_STACK_CHECK(&F, 287u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l1;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                gm_l2 = t13;
                {
                    for (;;) {
                        uint64_t t14 = gm_l2;
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t16 = (t14 < t15);
                        if (!t16) {
                            goto gm_lb4;
                        }
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t19 = gm_l2;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                        uint8_t t21 = (!(t20 == ((uint8_t)10ULL)));
                        if (!t21) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 253, 52);
                            uint64_t t25 = r23;
                            gm_l2 = t25;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t26 = gm_l2;
                gm_l3 = t26;
                {
                    {
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = gm_l1;
                        uint8_t t29 = (t27 > t28);
                        if (!t29) {
                            goto gm_lb8;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_sub_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 35);
                        uint64_t t35 = r33;
                        if ((uintptr_t)t35 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t35, t31, gm_src3d0v42kavhv7, 255, 33);
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t35 * 1));
                        uint8_t t37 = ((t36 == ((uint8_t)13ULL)));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        uint64_t t38 = gm_l3;
                        uint64_t r39; bool o40 = __builtin_sub_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 59);
                        uint64_t t41 = r39;
                        gm_l3 = t41;
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t44 = gm_l1;
                uint64_t t45 = gm_l3;
                uint64_t t46 = (uintptr_t)t44;
                uint64_t t47 = (uintptr_t)t45;
                if (t46 > t47 || t47 > (uintptr_t)t43) gm_trap_slice(t46, t47, t43, gm_src3d0v42kavhv7, 256, 15);
                uint64_t t48 = ((uintptr_t)t45) - (uintptr_t)t44;
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t42 + (uintptr_t)t44 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
                gm_b0_1 t50 = gm_f_for_body_sgr2r09(cx->env, cx->hctx, cx, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t51 = gm_l2;
                uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                if (o53) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 257, 17);
                uint64_t t54 = r52;
                gm_l1 = t54;
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_snhh6ss(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lines_9uns0k2 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* end */
    uint64_t gm_l3; /* line_end */
    GM_STACK_CHECK(&F, 287u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l1;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                gm_l2 = t13;
                {
                    for (;;) {
                        uint64_t t14 = gm_l2;
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t16 = (t14 < t15);
                        if (!t16) {
                            goto gm_lb4;
                        }
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t19 = gm_l2;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                        uint8_t t21 = (!(t20 == ((uint8_t)10ULL)));
                        if (!t21) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 253, 52);
                            uint64_t t25 = r23;
                            gm_l2 = t25;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t26 = gm_l2;
                gm_l3 = t26;
                {
                    {
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = gm_l1;
                        uint8_t t29 = (t27 > t28);
                        if (!t29) {
                            goto gm_lb8;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_sub_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 35);
                        uint64_t t35 = r33;
                        if ((uintptr_t)t35 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t35, t31, gm_src3d0v42kavhv7, 255, 33);
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t35 * 1));
                        uint8_t t37 = ((t36 == ((uint8_t)13ULL)));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        uint64_t t38 = gm_l3;
                        uint64_t r39; bool o40 = __builtin_sub_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 59);
                        uint64_t t41 = r39;
                        gm_l3 = t41;
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t44 = gm_l1;
                uint64_t t45 = gm_l3;
                uint64_t t46 = (uintptr_t)t44;
                uint64_t t47 = (uintptr_t)t45;
                if (t46 > t47 || t47 > (uintptr_t)t43) gm_trap_slice(t46, t47, t43, gm_src3d0v42kavhv7, 256, 15);
                uint64_t t48 = ((uintptr_t)t45) - (uintptr_t)t44;
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t42 + (uintptr_t)t44 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
                gm_b0_1 t50 = gm_f_for_body_jvjn1fs(cx->env, cx->hctx, cx, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t51 = gm_l2;
                uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                if (o53) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 257, 17);
                uint64_t t54 = r52;
                gm_l1 = t54;
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sqdm19s(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lines_9uns0k2 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* end */
    uint64_t gm_l3; /* line_end */
    GM_STACK_CHECK(&F, 287u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l1;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                gm_l2 = t13;
                {
                    for (;;) {
                        uint64_t t14 = gm_l2;
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t16 = (t14 < t15);
                        if (!t16) {
                            goto gm_lb4;
                        }
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t19 = gm_l2;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                        uint8_t t21 = (!(t20 == ((uint8_t)10ULL)));
                        if (!t21) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 253, 52);
                            uint64_t t25 = r23;
                            gm_l2 = t25;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t26 = gm_l2;
                gm_l3 = t26;
                {
                    {
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = gm_l1;
                        uint8_t t29 = (t27 > t28);
                        if (!t29) {
                            goto gm_lb8;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_sub_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 35);
                        uint64_t t35 = r33;
                        if ((uintptr_t)t35 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t35, t31, gm_src3d0v42kavhv7, 255, 33);
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t35 * 1));
                        uint8_t t37 = ((t36 == ((uint8_t)13ULL)));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        uint64_t t38 = gm_l3;
                        uint64_t r39; bool o40 = __builtin_sub_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 59);
                        uint64_t t41 = r39;
                        gm_l3 = t41;
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t44 = gm_l1;
                uint64_t t45 = gm_l3;
                uint64_t t46 = (uintptr_t)t44;
                uint64_t t47 = (uintptr_t)t45;
                if (t46 > t47 || t47 > (uintptr_t)t43) gm_trap_slice(t46, t47, t43, gm_src3d0v42kavhv7, 256, 15);
                uint64_t t48 = ((uintptr_t)t45) - (uintptr_t)t44;
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t42 + (uintptr_t)t44 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
                gm_b0_1 t50 = gm_f_for_body_vetgq3s(cx->env, cx->hctx, cx, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t51 = gm_l2;
                uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                if (o53) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 257, 17);
                uint64_t t54 = r52;
                gm_l1 = t54;
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sssrp43(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lines_9uns0k2 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* end */
    uint64_t gm_l3; /* line_end */
    GM_STACK_CHECK(&F, 287u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l1;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                gm_l2 = t13;
                {
                    for (;;) {
                        uint64_t t14 = gm_l2;
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t16 = (t14 < t15);
                        if (!t16) {
                            goto gm_lb4;
                        }
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t19 = gm_l2;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                        uint8_t t21 = (!(t20 == ((uint8_t)10ULL)));
                        if (!t21) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 253, 52);
                            uint64_t t25 = r23;
                            gm_l2 = t25;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t26 = gm_l2;
                gm_l3 = t26;
                {
                    {
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = gm_l1;
                        uint8_t t29 = (t27 > t28);
                        if (!t29) {
                            goto gm_lb8;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_sub_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 35);
                        uint64_t t35 = r33;
                        if ((uintptr_t)t35 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t35, t31, gm_src3d0v42kavhv7, 255, 33);
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t35 * 1));
                        uint8_t t37 = ((t36 == ((uint8_t)13ULL)));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        uint64_t t38 = gm_l3;
                        uint64_t r39; bool o40 = __builtin_sub_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 59);
                        uint64_t t41 = r39;
                        gm_l3 = t41;
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t44 = gm_l1;
                uint64_t t45 = gm_l3;
                uint64_t t46 = (uintptr_t)t44;
                uint64_t t47 = (uintptr_t)t45;
                if (t46 > t47 || t47 > (uintptr_t)t43) gm_trap_slice(t46, t47, t43, gm_src3d0v42kavhv7, 256, 15);
                uint64_t t48 = ((uintptr_t)t45) - (uintptr_t)t44;
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t42 + (uintptr_t)t44 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
                gm_b0_1 t50 = gm_f_for_body_tdd1e60(cx->env, cx->hctx, cx, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t51 = gm_l2;
                uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                if (o53) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 257, 17);
                uint64_t t54 = r52;
                gm_l1 = t54;
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sui70hp(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lines_9uns0k2 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* end */
    uint64_t gm_l3; /* line_end */
    GM_STACK_CHECK(&F, 287u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l1;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                gm_l2 = t13;
                {
                    for (;;) {
                        uint64_t t14 = gm_l2;
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t16 = (t14 < t15);
                        if (!t16) {
                            goto gm_lb4;
                        }
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t19 = gm_l2;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                        uint8_t t21 = (!(t20 == ((uint8_t)10ULL)));
                        if (!t21) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 253, 52);
                            uint64_t t25 = r23;
                            gm_l2 = t25;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t26 = gm_l2;
                gm_l3 = t26;
                {
                    {
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = gm_l1;
                        uint8_t t29 = (t27 > t28);
                        if (!t29) {
                            goto gm_lb8;
                        }
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_sub_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 35);
                        uint64_t t35 = r33;
                        if ((uintptr_t)t35 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t35, t31, gm_src3d0v42kavhv7, 255, 33);
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t35 * 1));
                        uint8_t t37 = ((t36 == ((uint8_t)13ULL)));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        uint64_t t38 = gm_l3;
                        uint64_t r39; bool o40 = __builtin_sub_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 255, 59);
                        uint64_t t41 = r39;
                        gm_l3 = t41;
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t44 = gm_l1;
                uint64_t t45 = gm_l3;
                uint64_t t46 = (uintptr_t)t44;
                uint64_t t47 = (uintptr_t)t45;
                if (t46 > t47 || t47 > (uintptr_t)t43) gm_trap_slice(t46, t47, t43, gm_src3d0v42kavhv7, 256, 15);
                uint64_t t48 = ((uintptr_t)t45) - (uintptr_t)t44;
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t42 + (uintptr_t)t44 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
                gm_b0_1 t50 = gm_f_for_body_2r0tfpa(cx->env, cx->hctx, cx, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t51 = gm_l2;
                uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                if (o53) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 257, 17);
                uint64_t t54 = r52;
                gm_l1 = t54;
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) uint8_t gm_f_matches_at_jjpfr5u(gm_b16_8 a0, gm_b16_8 a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_matches_at_jjpfr5u F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* needle */
    uint64_t gm_l2; /* at */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* j */
    GM_STACK_CHECK_SHALLOW(&F, 182u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l3 = t7;
    {
        for (;;) {
            uint64_t t8 = gm_l4;
            uint64_t t9 = gm_l3;
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t11 = gm_l4;
                        gm_l5 = t11;
                        void * t12 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t14 = gm_l2;
                        uint64_t t15 = gm_l5;
                        uint64_t r16; bool o17 = __builtin_add_overflow(t14, t15, &r16);
                        if (o17) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 61, 14);
                        uint64_t t18 = r16;
                        if ((uintptr_t)t18 >= (uintptr_t)(t13)) gm_trap_index((uintptr_t)t18, t13, gm_src3d0v42kavhv7, 61, 12);
                        uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t12) + (uintptr_t)t18 * 1));
                        void * t20 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t22 = gm_l5;
                        uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)t20) + (uintptr_t)t22 * 1));
                        uint8_t t24 = (!(t19 == t23));
                        if (t24) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src3d0v42kavhv7, 60, 5);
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
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_replace_alloc_t7hndlq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_replace_alloc_t7hndlq F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* from */
    gm_b16_8 gm_l2; /* to */
    uint64_t gm_l3; /* n */
    gm_b16_8 gm_l4; /* out */
    uint64_t gm_l5; /* at */
    gm_b16_8 gm_l6; /* rest */
    uint64_t gm_l7; /* i */
    GM_STACK_CHECK(&F, 865u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l8;
    gm_b16_8 t5 = gm_l0;
    gm_b16_8 t6 = gm_l1;
    uint64_t t7 = gm_f_count_9fkti0l(t5, t6);
    gm_l3 = t7;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t9 = gm_l3;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t r11; bool o12 = __builtin_mul_overflow(t9, t10, &r11);
    if (o12) gm_trap("integer overflow in `*`", gm_src3d0v42kavhv7, 326, 29);
    uint64_t t13 = r11;
    uint64_t r14; bool o15 = __builtin_sub_overflow(t8, t13, &r14);
    if (o15) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 326, 21);
    uint64_t t16 = r14;
    uint64_t t17 = gm_l3;
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t r19; bool o20 = __builtin_mul_overflow(t17, t18, &r19);
    if (o20) gm_trap("integer overflow in `*`", gm_src3d0v42kavhv7, 326, 44);
    uint64_t t21 = r19;
    uint64_t r22; bool o23 = __builtin_add_overflow(t16, t21, &r22);
    if (o23) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 326, 21);
    uint64_t t24 = r22;
    gm_b16_8 t25 = gm_f_make_2ip78bj((void *)NULL, cx, NULL, t24, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kncs61m5v5l)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t25;
    gm_l5 = ((uint64_t)0ULL);
    gm_b16_8 t26 = gm_l0;
    gm_l6 = t26;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                gm_b16_8 t27 = gm_l6;
                gm_b16_8 t28 = gm_l1;
                gm_tf5srh4mp4b3i t29 = gm_f_find_nab29co(t27, t28);
                gm_l8 = t29;
                uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                if (t30) {
                    uint64_t t31 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
                    gm_l7 = t31;
                } else {
                    goto gm_lb1;
                }
                void * t32 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t34 = gm_l5;
                uint64_t t35 = gm_l5;
                uint64_t t36 = gm_l7;
                uint64_t r37; bool o38 = __builtin_add_overflow(t35, t36, &r37);
                if (o38) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 331, 17);
                uint64_t t39 = r37;
                uint64_t t40 = (uintptr_t)t34;
                uint64_t t41 = (uintptr_t)t39;
                if (t40 > t41 || t41 > (uintptr_t)t33) gm_trap_slice(t40, t41, t33, gm_src3d0v42kavhv7, 331, 9);
                uint64_t t42 = ((uintptr_t)t39) - (uintptr_t)t34;
                gm_b16_8 t43;
                GM_ST(void *, (uint8_t *)&t43, (void *)(((uint8_t *)t32 + (uintptr_t)t34 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(t42));
                void * t44 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t46 = gm_l7;
                uint64_t t47 = (uintptr_t)((uint64_t)0ULL);
                uint64_t t48 = (uintptr_t)t46;
                if (t47 > t48 || t48 > (uintptr_t)t45) gm_trap_slice(t47, t48, t45, gm_src3d0v42kavhv7, 331, 35);
                uint64_t t49 = ((uintptr_t)t46) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t50;
                GM_ST(void *, (uint8_t *)&t50, (void *)(((uint8_t *)t44 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(t49));
                gm_f_copy_from_f7j6p05(t43, t50);
                uint64_t t51 = gm_l5;
                uint64_t t52 = gm_l7;
                uint64_t r53; bool o54 = __builtin_add_overflow(t51, t52, &r53);
                if (o54) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 332, 9);
                uint64_t t55 = r53;
                gm_l5 = t55;
                void * t56 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t58 = gm_l5;
                uint64_t t59 = gm_l5;
                uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t r61; bool o62 = __builtin_add_overflow(t59, t60, &r61);
                if (o62) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 333, 17);
                uint64_t t63 = r61;
                uint64_t t64 = (uintptr_t)t58;
                uint64_t t65 = (uintptr_t)t63;
                if (t64 > t65 || t65 > (uintptr_t)t57) gm_trap_slice(t64, t65, t57, gm_src3d0v42kavhv7, 333, 9);
                uint64_t t66 = ((uintptr_t)t63) - (uintptr_t)t58;
                gm_b16_8 t67;
                GM_ST(void *, (uint8_t *)&t67, (void *)(((uint8_t *)t56 + (uintptr_t)t58 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(t66));
                gm_b16_8 t68 = gm_l2;
                gm_f_copy_from_f7j6p05(t67, t68);
                uint64_t t69 = gm_l5;
                uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t r71; bool o72 = __builtin_add_overflow(t69, t70, &r71);
                if (o72) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 334, 9);
                uint64_t t73 = r71;
                gm_l5 = t73;
                void * t74 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t76 = gm_l7;
                uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t r78; bool o79 = __builtin_add_overflow(t76, t77, &r78);
                if (o79) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 335, 21);
                uint64_t t80 = r78;
                uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t82 = (uintptr_t)t80;
                uint64_t t83 = (uintptr_t)t81;
                if (t82 > t83 || t83 > (uintptr_t)t75) gm_trap_slice(t82, t83, t75, gm_src3d0v42kavhv7, 335, 16);
                uint64_t t84 = ((uintptr_t)t81) - (uintptr_t)t80;
                gm_b16_8 t85;
                GM_ST(void *, (uint8_t *)&t85, (void *)(((uint8_t *)t74 + (uintptr_t)t80 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t85 + 8, (uintptr_t)(t84));
                gm_l6 = t85;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t86 = GM_LD(void *, ((uint8_t *)&gm_l4));
    uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint64_t t88 = gm_l5;
    uint64_t t89 = gm_l5;
    uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint64_t r91; bool o92 = __builtin_add_overflow(t89, t90, &r91);
    if (o92) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 337, 13);
    uint64_t t93 = r91;
    uint64_t t94 = (uintptr_t)t88;
    uint64_t t95 = (uintptr_t)t93;
    if (t94 > t95 || t95 > (uintptr_t)t87) gm_trap_slice(t94, t95, t87, gm_src3d0v42kavhv7, 337, 5);
    uint64_t t96 = ((uintptr_t)t93) - (uintptr_t)t88;
    gm_b16_8 t97;
    GM_ST(void *, (uint8_t *)&t97, (void *)(((uint8_t *)t86 + (uintptr_t)t88 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t97 + 8, (uintptr_t)(t96));
    gm_b16_8 t98 = gm_l6;
    gm_f_copy_from_f7j6p05(t97, t98);
    gm_b16_8 t99 = gm_l4;
    F.ret = t99;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_replace_lf6hcmn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3) {
    struct gm_fr_replace_lf6hcmn F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* s */
    gm_b16_8 gm_l2; /* from */
    gm_b16_8 gm_l3; /* to */
    gm_b16_8 gm_l4; /* rest */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK(&F, 402u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tf5srh4mp4b3i gm_l6;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t6 = ((t5 == ((uint64_t)0ULL)));
    if (t6) {
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(gm_s6hiq18oa7ku0));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(31));
        gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t7)), GM_LD(uintptr_t, ((uint8_t *)&t7) + 8), gm_src3d0v42kavhv7, 311, 24);
    }
    gm_b16_8 t8 = gm_l1;
    gm_l4 = t8;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                gm_b16_8 t9 = gm_l4;
                gm_b16_8 t10 = gm_l2;
                gm_tf5srh4mp4b3i t11 = gm_f_find_nab29co(t9, t10);
                gm_l6 = t11;
                uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                if (t12) {
                    uint64_t t13 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                    gm_l5 = t13;
                } else {
                    goto gm_lb1;
                }
                void * t14 = gm_l0;
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t17 = gm_l5;
                uint64_t t18 = (uintptr_t)((uint64_t)0ULL);
                uint64_t t19 = (uintptr_t)t17;
                if (t18 > t19 || t19 > (uintptr_t)t16) gm_trap_slice(t18, t19, t16, gm_src3d0v42kavhv7, 315, 20);
                uint64_t t20 = ((uintptr_t)t17) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t21;
                GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t15 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
                gm_b0_1 t22 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t14, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t23 = gm_l0;
                gm_b16_8 t24 = gm_l3;
                gm_b0_1 t25 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t23, t24);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t28 = gm_l5;
                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t r30; bool o31 = __builtin_add_overflow(t28, t29, &r30);
                if (o31) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 317, 21);
                uint64_t t32 = r30;
                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t34 = (uintptr_t)t32;
                uint64_t t35 = (uintptr_t)t33;
                if (t34 > t35 || t35 > (uintptr_t)t27) gm_trap_slice(t34, t35, t27, gm_src3d0v42kavhv7, 317, 16);
                uint64_t t36 = ((uintptr_t)t33) - (uintptr_t)t32;
                gm_b16_8 t37;
                GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t26 + (uintptr_t)t32 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(t36));
                gm_l4 = t37;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t38 = gm_l0;
    gm_b16_8 t39 = gm_l4;
    gm_b0_1 t40 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t38, t39);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_rfind_ai5s2js(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_rfind_ai5s2js F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* needle */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 243u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t7 = (t5 > t6);
    if (t7) {
        gm_tf5srh4mp4b3i t8;
        memset(&t8, 0, sizeof t8);
        F.ret = t8;
        goto gm_fret;
    }
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t r11; bool o12 = __builtin_sub_overflow(t9, t10, &r11);
    if (o12) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 119, 10);
    uint64_t t13 = r11;
    uint64_t r14; bool o15 = __builtin_add_overflow(t13, ((uint64_t)1ULL), &r14);
    if (o15) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 119, 10);
    uint64_t t16 = r14;
    gm_l2 = t16;
    {
        for (;;) {
            uint64_t t17 = gm_l2;
            uint8_t t18 = (t17 > ((uint64_t)0ULL));
            if (!t18) {
                goto gm_lb1;
            }
            {
                uint64_t t19 = gm_l2;
                uint64_t r20; bool o21 = __builtin_sub_overflow(t19, ((uint64_t)1ULL), &r20);
                if (o21) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 121, 9);
                uint64_t t22 = r20;
                gm_l2 = t22;
                gm_b16_8 t23 = gm_l0;
                gm_b16_8 t24 = gm_l1;
                uint64_t t25 = gm_l2;
                uint8_t t26 = gm_f_matches_at_jjpfr5u(t23, t24, t25);
                if (t26) {
                    uint64_t t27 = gm_l2;
                    gm_tf5srh4mp4b3i t28;
                    GM_ST(uint8_t, (uint8_t *)&t28 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t28 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t28 + 12, 0);
                    GM_ST(uint64_t, ((uint8_t *)&t28), t27);
                    ((uint8_t *)&t28)[8] = 1;
                    F.ret = t28;
                    goto gm_fret;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t29;
    memset(&t29, 0, sizeof t29);
    F.ret = t29;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_right_shift_22mtui8(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_right_shift_22mtui8 F;
    void * gm_l0; /* a */
    uint32_t gm_l1; /* k */
    uint64_t gm_l2; /* r */
    uint64_t gm_l3; /* w */
    uint64_t gm_l4; /* n */
    uint64_t gm_l5; /* mask */
    uint64_t gm_l6; /* dig */
    uint64_t gm_l7; /* dig */
    GM_STACK_CHECK_SHALLOW(&F, 652u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = ((uint64_t)0ULL);
    gm_l3 = ((uint64_t)0ULL);
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t14 = gm_l4;
            uint32_t t15 = gm_l1;
            unsigned __int128 n16 = (unsigned __int128)t15;
            if (n16 >= 64) gm_trap_shift((uint64_t)n16, "u64", gm_src3d0v42kavhv7, 483, 12);
            uint64_t t17 = (uint64_t)(t14 >> (int)n16);
            uint8_t t18 = ((t17 == ((uint64_t)0ULL)));
            if (!t18) {
                goto gm_lb1;
            }
            {
                uint64_t t19 = gm_l2;
                void * t20 = gm_l0;
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 800));
                uint8_t t22 = (t19 >= t21);
                if (t22) {
                    uint64_t t23 = gm_l4;
                    uint8_t t24 = ((t23 == ((uint64_t)0ULL)));
                    if (t24) {
                        void * t25 = gm_l0;
                        GM_ST(uint64_t, (((uint8_t *)t25) + 800), ((uint64_t)0ULL));
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    {
                        for (;;) {
                            uint64_t t26 = gm_l4;
                            uint32_t t27 = gm_l1;
                            unsigned __int128 n28 = (unsigned __int128)t27;
                            if (n28 >= 64) gm_trap_shift((uint64_t)n28, "u64", gm_src3d0v42kavhv7, 489, 20);
                            uint64_t t29 = (uint64_t)(t26 >> (int)n28);
                            uint8_t t30 = ((t29 == ((uint64_t)0ULL)));
                            if (!t30) {
                                goto gm_lb4;
                            }
                            {
                                uint64_t t31 = gm_l4;
                                uint64_t r32; bool o33 = __builtin_mul_overflow(t31, ((uint64_t)10ULL), &r32);
                                if (o33) gm_trap("integer overflow in `*`", gm_src3d0v42kavhv7, 490, 17);
                                uint64_t t34 = r32;
                                gm_l4 = t34;
                                uint64_t t35 = gm_l2;
                                uint64_t r36; bool o37 = __builtin_add_overflow(t35, ((uint64_t)1ULL), &r36);
                                if (o37) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 491, 17);
                                uint64_t t38 = r36;
                                gm_l2 = t38;
                            }
gm_lb6:;
                        }
                    }
gm_lb4:;
                    goto gm_lb1;
                }
                uint64_t t39 = gm_l4;
                uint64_t r40; bool o41 = __builtin_mul_overflow(t39, ((uint64_t)10ULL), &r40);
                if (o41) gm_trap("integer overflow in `*`", gm_src3d0v42kavhv7, 495, 13);
                uint64_t t42 = r40;
                void * t43 = gm_l0;
                uint64_t t44 = gm_l2;
                if ((uintptr_t)t44 >= (uintptr_t)(((uint64_t)800ULL))) gm_trap_index((uintptr_t)t44, ((uint64_t)800ULL), gm_src3d0v42kavhv7, 495, 26);
                uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)t43) + (uintptr_t)t44 * 1));
                uint64_t t46 = (uint64_t)t45;
                uint64_t r47; bool o48 = __builtin_add_overflow(t42, t46, &r47);
                if (o48) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 495, 13);
                uint64_t t49 = r47;
                gm_l4 = t49;
                uint64_t t50 = gm_l2;
                uint64_t r51; bool o52 = __builtin_add_overflow(t50, ((uint64_t)1ULL), &r51);
                if (o52) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 496, 9);
                uint64_t t53 = r51;
                gm_l2 = t53;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t54 = gm_l0;
    void * t55 = gm_l0;
    int64_t t56 = GM_LD(int64_t, (((uint8_t *)t55) + 808));
    uint64_t t57 = gm_l2;
    if (!((uint64_t)(t57) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src3d0v42kavhv7, 498, 13);
    int64_t t58 = (int64_t)t57;
    int64_t r59; bool o60 = __builtin_sub_overflow(t58, ((int64_t)1LL), &r59);
    if (o60) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 498, 13);
    int64_t t61 = r59;
    int64_t r62; bool o63 = __builtin_sub_overflow(t56, t61, &r62);
    if (o63) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 498, 5);
    int64_t t64 = r62;
    GM_ST(int64_t, (((uint8_t *)t54) + 808), t64);
    uint32_t t65 = gm_l1;
    unsigned __int128 n66 = (unsigned __int128)t65;
    if (n66 >= 64) gm_trap_shift((uint64_t)n66, "u64", gm_src3d0v42kavhv7, 499, 18);
    uint64_t r67 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n66);
    bool o68 = (uint64_t)(r67 >> (int)n66) != ((uint64_t)1ULL);
    if (o68) gm_trap("integer overflow in `<<`", gm_src3d0v42kavhv7, 499, 18);
    uint64_t t69 = r67;
    uint64_t r70; bool o71 = __builtin_sub_overflow(t69, ((uint64_t)1ULL), &r70);
    if (o71) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 499, 17);
    uint64_t t72 = r70;
    gm_l5 = t72;
    {
        for (;;) {
            uint64_t t73 = gm_l2;
            void * t74 = gm_l0;
            uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)t74) + 800));
            uint8_t t76 = (t73 < t75);
            if (!t76) {
                goto gm_lb7;
            }
            {
                uint64_t t77 = gm_l4;
                uint32_t t78 = gm_l1;
                unsigned __int128 n79 = (unsigned __int128)t78;
                if (n79 >= 64) gm_trap_shift((uint64_t)n79, "u64", gm_src3d0v42kavhv7, 501, 16);
                uint64_t t80 = (uint64_t)(t77 >> (int)n79);
                gm_l6 = t80;
                uint64_t t81 = gm_l4;
                uint64_t t82 = gm_l5;
                uint64_t t83 = (uint64_t)(t81 & t82);
                gm_l4 = t83;
                void * t84 = gm_l0;
                uint64_t t85 = gm_l3;
                if ((uintptr_t)t85 >= (uintptr_t)(((uint64_t)800ULL))) gm_trap_index((uintptr_t)t85, ((uint64_t)800ULL), gm_src3d0v42kavhv7, 503, 9);
                uint64_t t86 = gm_l6;
                if (!((uint64_t)(t86) <= 255ULL)) gm_trap("integer conversion out of range", gm_src3d0v42kavhv7, 503, 18);
                uint8_t t87 = (uint8_t)t86;
                GM_ST(uint8_t, (((uint8_t *)t84) + (uintptr_t)t85 * 1), t87);
                uint64_t t88 = gm_l3;
                uint64_t r89; bool o90 = __builtin_add_overflow(t88, ((uint64_t)1ULL), &r89);
                if (o90) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 504, 9);
                uint64_t t91 = r89;
                gm_l3 = t91;
                uint64_t t92 = gm_l4;
                uint64_t r93; bool o94 = __builtin_mul_overflow(t92, ((uint64_t)10ULL), &r93);
                if (o94) gm_trap("integer overflow in `*`", gm_src3d0v42kavhv7, 505, 13);
                uint64_t t95 = r93;
                void * t96 = gm_l0;
                uint64_t t97 = gm_l2;
                if ((uintptr_t)t97 >= (uintptr_t)(((uint64_t)800ULL))) gm_trap_index((uintptr_t)t97, ((uint64_t)800ULL), gm_src3d0v42kavhv7, 505, 26);
                uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)t96) + (uintptr_t)t97 * 1));
                uint64_t t99 = (uint64_t)t98;
                uint64_t r100; bool o101 = __builtin_add_overflow(t95, t99, &r100);
                if (o101) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 505, 13);
                uint64_t t102 = r100;
                gm_l4 = t102;
                uint64_t t103 = gm_l2;
                uint64_t r104; bool o105 = __builtin_add_overflow(t103, ((uint64_t)1ULL), &r104);
                if (o105) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 506, 9);
                uint64_t t106 = r104;
                gm_l2 = t106;
            }
gm_lb9:;
        }
    }
gm_lb7:;
    {
        for (;;) {
            uint64_t t107 = gm_l4;
            uint8_t t108 = (t107 > ((uint64_t)0ULL));
            if (!t108) {
                goto gm_lb10;
            }
            {
                uint64_t t109 = gm_l4;
                uint32_t t110 = gm_l1;
                unsigned __int128 n111 = (unsigned __int128)t110;
                if (n111 >= 64) gm_trap_shift((uint64_t)n111, "u64", gm_src3d0v42kavhv7, 509, 16);
                uint64_t t112 = (uint64_t)(t109 >> (int)n111);
                gm_l7 = t112;
                uint64_t t113 = gm_l4;
                uint64_t t114 = gm_l5;
                uint64_t t115 = (uint64_t)(t113 & t114);
                gm_l4 = t115;
                uint64_t t116 = gm_l3;
                uint8_t t117 = (t116 < ((uint64_t)800ULL));
                if (t117) {
                    void * t118 = gm_l0;
                    uint64_t t119 = gm_l3;
                    uint64_t t120 = gm_l7;
                    if (!((uint64_t)(t120) <= 255ULL)) gm_trap("integer conversion out of range", gm_src3d0v42kavhv7, 512, 22);
                    uint8_t t121 = (uint8_t)t120;
                    GM_ST(uint8_t, (((uint8_t *)t118) + (uintptr_t)t119 * 1), t121);
                    uint64_t t122 = gm_l3;
                    uint64_t r123; bool o124 = __builtin_add_overflow(t122, ((uint64_t)1ULL), &r123);
                    if (o124) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 513, 13);
                    uint64_t t125 = r123;
                    gm_l3 = t125;
                } else {
                    uint64_t t126 = gm_l7;
                    uint8_t t127 = (t126 > ((uint64_t)0ULL));
                    if (t127) {
                        void * t128 = gm_l0;
                        GM_ST(uint8_t, (((uint8_t *)t128) + 816), ((uint8_t)1ULL));
                    }
                }
                uint64_t t129 = gm_l4;
                uint64_t r130; bool o131 = __builtin_mul_overflow(t129, ((uint64_t)10ULL), &r130);
                if (o131) gm_trap("integer overflow in `*`", gm_src3d0v42kavhv7, 517, 9);
                uint64_t t132 = r130;
                gm_l4 = t132;
            }
gm_lb12:;
        }
    }
gm_lb10:;
    void * t133 = gm_l0;
    uint64_t t134 = gm_l3;
    GM_ST(uint64_t, (((uint8_t *)t133) + 800), t134);
    void * t135 = gm_l0;
    gm_f_trim_decimal_56e5p3i(t135);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint64_t gm_f_rounded_integer_f0bb6k4(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_rounded_integer_f0bb6k4 F;
    void * gm_l0; /* a */
    uint64_t gm_l1; /* dp */
    uint64_t gm_l2; /* n */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 286u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t8 = gm_l0;
    int64_t t9 = GM_LD(int64_t, (((uint8_t *)t8) + 808));
    uint8_t t10 = (t9 < ((int64_t)0LL));
    if (t10) {
        F.ret = ((uint64_t)0ULL);
        goto gm_fret;
    }
    void * t11 = gm_l0;
    int64_t t12 = GM_LD(int64_t, (((uint8_t *)t11) + 808));
    if (!((int64_t)(t12) >= 0)) gm_trap("integer conversion out of range", gm_src3d0v42kavhv7, 587, 11);
    uint64_t t13 = (uint64_t)t12;
    gm_l1 = t13;
    gm_l2 = ((uint64_t)0ULL);
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t14 = gm_l3;
            uint64_t t15 = gm_l1;
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            uint64_t t17 = gm_l3;
            void * t18 = gm_l0;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)t18) + 800));
            uint8_t t20 = (t17 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                uint64_t t21 = gm_l2;
                uint64_t r22; bool o23 = __builtin_mul_overflow(t21, ((uint64_t)10ULL), &r22);
                if (o23) gm_trap("integer overflow in `*`", gm_src3d0v42kavhv7, 591, 13);
                uint64_t t24 = r22;
                void * t25 = gm_l0;
                uint64_t t26 = gm_l3;
                if ((uintptr_t)t26 >= (uintptr_t)(((uint64_t)800ULL))) gm_trap_index((uintptr_t)t26, ((uint64_t)800ULL), gm_src3d0v42kavhv7, 591, 26);
                uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)t25) + (uintptr_t)t26 * 1));
                uint64_t t28 = (uint64_t)t27;
                uint64_t r29; bool o30 = __builtin_add_overflow(t24, t28, &r29);
                if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 591, 13);
                uint64_t t31 = r29;
                gm_l2 = t31;
                uint64_t t32 = gm_l3;
                uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
                if (o34) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 592, 9);
                uint64_t t35 = r33;
                gm_l3 = t35;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        for (;;) {
            uint64_t t36 = gm_l3;
            uint64_t t37 = gm_l1;
            uint8_t t38 = (t36 < t37);
            if (!t38) {
                goto gm_lb4;
            }
            {
                uint64_t t39 = gm_l2;
                uint64_t r40; bool o41 = __builtin_mul_overflow(t39, ((uint64_t)10ULL), &r40);
                if (o41) gm_trap("integer overflow in `*`", gm_src3d0v42kavhv7, 595, 9);
                uint64_t t42 = r40;
                gm_l2 = t42;
                uint64_t t43 = gm_l3;
                uint64_t r44; bool o45 = __builtin_add_overflow(t43, ((uint64_t)1ULL), &r44);
                if (o45) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 596, 9);
                uint64_t t46 = r44;
                gm_l3 = t46;
            }
gm_lb6:;
        }
    }
gm_lb4:;
    void * t47 = gm_l0;
    uint64_t t48 = gm_l1;
    uint8_t t49 = gm_f_should_round_up_s6nkn8b(t47, t48);
    if (t49) {
        uint64_t t50 = gm_l2;
        uint64_t r51; bool o52 = __builtin_add_overflow(t50, ((uint64_t)1ULL), &r51);
        if (o52) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 598, 33);
        uint64_t t53 = r51;
        gm_l2 = t53;
    }
    uint64_t t54 = gm_l2;
    F.ret = t54;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_shift_3amrqim(void * a0, int64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_shift_3amrqim F;
    void * gm_l0; /* a */
    int64_t gm_l1; /* k */
    int64_t gm_l2; /* left */
    int64_t gm_l3; /* right */
    GM_STACK_CHECK_SHALLOW(&F, 197u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t8) + 800));
    uint8_t t10 = ((t9 == ((uint64_t)0ULL)));
    if (t10) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    int64_t t11 = gm_l1;
    gm_l2 = t11;
    {
        for (;;) {
            int64_t t12 = gm_l2;
            uint8_t t13 = (t12 > ((int64_t)60LL));
            if (!t13) {
                goto gm_lb1;
            }
            {
                void * t14 = gm_l0;
                gm_f_left_shift_77i68r4(t14, ((uint32_t)60ULL));
                int64_t t15 = gm_l2;
                int64_t r16; bool o17 = __builtin_sub_overflow(t15, ((int64_t)60LL), &r16);
                if (o17) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 562, 9);
                int64_t t18 = r16;
                gm_l2 = t18;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    int64_t t19 = gm_l2;
    uint8_t t20 = (t19 > ((int64_t)0LL));
    if (t20) {
        void * t21 = gm_l0;
        int64_t t22 = gm_l2;
        if (!((int64_t)(t22) >= 0 && (int64_t)(t22) <= 4294967295LL)) gm_trap("integer conversion out of range", gm_src3d0v42kavhv7, 564, 33);
        uint32_t t23 = (uint32_t)t22;
        gm_f_left_shift_77i68r4(t21, t23);
    }
    int64_t t24 = gm_l1;
    if (t24 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 565, 14);
    int64_t t25 = (int64_t)((uint64_t)0 - (uint64_t)t24);
    gm_l3 = t25;
    {
        for (;;) {
            int64_t t26 = gm_l3;
            uint8_t t27 = (t26 > ((int64_t)60LL));
            if (!t27) {
                goto gm_lb4;
            }
            {
                void * t28 = gm_l0;
                gm_f_right_shift_22mtui8(t28, ((uint32_t)60ULL));
                int64_t t29 = gm_l3;
                int64_t r30; bool o31 = __builtin_sub_overflow(t29, ((int64_t)60LL), &r30);
                if (o31) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 568, 9);
                int64_t t32 = r30;
                gm_l3 = t32;
            }
gm_lb6:;
        }
    }
gm_lb4:;
    int64_t t33 = gm_l3;
    uint8_t t34 = (t33 > ((int64_t)0LL));
    if (t34) {
        void * t35 = gm_l0;
        int64_t t36 = gm_l3;
        if (!((int64_t)(t36) >= 0 && (int64_t)(t36) <= 4294967295LL)) gm_trap("integer conversion out of range", gm_src3d0v42kavhv7, 570, 35);
        uint32_t t37 = (uint32_t)t36;
        gm_f_right_shift_22mtui8(t35, t37);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint8_t gm_f_should_round_up_s6nkn8b(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_should_round_up_s6nkn8b F;
    void * gm_l0; /* a */
    uint64_t gm_l1; /* nd */
    GM_STACK_CHECK_SHALLOW(&F, 160u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    uint64_t t4 = gm_l1;
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 800));
    uint8_t t7 = (t4 >= t6);
    if (t7) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        {
            void * t8 = gm_l0;
            uint64_t t9 = gm_l1;
            if ((uintptr_t)t9 >= (uintptr_t)(((uint64_t)800ULL))) gm_trap_index((uintptr_t)t9, ((uint64_t)800ULL), gm_src3d0v42kavhv7, 576, 8);
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t8) + (uintptr_t)t9 * 1));
            uint8_t t11 = ((t10 == ((uint8_t)5ULL)));
            if (!t11) {
                goto gm_lb2;
            }
            uint64_t t12 = gm_l1;
            uint64_t r13; bool o14 = __builtin_add_overflow(t12, ((uint64_t)1ULL), &r13);
            if (o14) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 576, 25);
            uint64_t t15 = r13;
            void * t16 = gm_l0;
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t16) + 800));
            uint8_t t18 = ((t15 == t17));
            if (!t18) {
                goto gm_lb2;
            }
            void * t19 = gm_l0;
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t19) + 816));
            uint8_t t21 = ((t20 == ((uint8_t)1ULL)));
            if (t21) {
                F.ret = ((uint8_t)1);
                goto gm_fret;
            }
            uint64_t t22 = gm_l1;
            uint8_t t23 = (t22 > ((uint64_t)0ULL));
            if (t23) {
                void * t24 = gm_l0;
                uint64_t t25 = gm_l1;
                uint64_t r26; bool o27 = __builtin_sub_overflow(t25, ((uint64_t)1ULL), &r26);
                if (o27) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 579, 31);
                uint64_t t28 = r26;
                if ((uintptr_t)t28 >= (uintptr_t)(((uint64_t)800ULL))) gm_trap_index((uintptr_t)t28, ((uint64_t)800ULL), gm_src3d0v42kavhv7, 579, 27);
                uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)t24) + (uintptr_t)t28 * 1));
                if (((uint8_t)2ULL) == 0) gm_trap("division by zero", gm_src3d0v42kavhv7, 579, 27);
                uint8_t t30 = (uint8_t)(t29 % ((uint8_t)2ULL));
                uint8_t t31 = ((t30 == ((uint8_t)1ULL)));
                gm_l2 = t31;
            } else {
                gm_l2 = ((uint8_t)0);
            }
            uint8_t t32 = gm_l2;
            F.ret = t32;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t33 = gm_l0;
    uint64_t t34 = gm_l1;
    if ((uintptr_t)t34 >= (uintptr_t)(((uint64_t)800ULL))) gm_trap_index((uintptr_t)t34, ((uint64_t)800ULL), gm_src3d0v42kavhv7, 581, 12);
    uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)t33) + (uintptr_t)t34 * 1));
    uint8_t t36 = (t35 >= ((uint8_t)5ULL));
    F.ret = t36;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_any_6nsc54n(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_any_6nsc54n F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* seps */
    uint64_t gm_l2; /* start */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK(&F, 349u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l6;
    gm_tf5srh4mp4b3i gm_l7;
    gm_l2 = ((uint64_t)0ULL);
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l3 = t10;
    {
        for (;;) {
            uint64_t t11 = gm_l4;
            uint64_t t12 = gm_l3;
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t14 = gm_l4;
                        gm_l5 = t14;
                        gm_b16_8 t15 = gm_l1;
                        void * t16 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t18 = gm_l5;
                        uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t16) + (uintptr_t)t18 * 1));
                        gm_tf5srh4mp4b3i t20 = gm_f_index_of_hdeg351(t15, t19);
                        gm_l7 = t20;
                        {
                            {
                                uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
                                if (t21) {
                                    goto gm_lb7;
                                }
                                gm_l6 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l6 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_src3d0v42kavhv7, 209, 12);
                        }
gm_lb6:;
                        uint8_t t22 = gm_l6;
                        if (t22) {
                            void * t23 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t25 = gm_l2;
                            uint64_t t26 = gm_l5;
                            uint64_t t27 = (uintptr_t)t25;
                            uint64_t t28 = (uintptr_t)t26;
                            if (t27 > t28 || t28 > (uintptr_t)t24) gm_trap_slice(t27, t28, t24, gm_src3d0v42kavhv7, 210, 19);
                            uint64_t t29 = ((uintptr_t)t26) - (uintptr_t)t25;
                            gm_b16_8 t30;
                            GM_ST(void *, (uint8_t *)&t30, (void *)(((uint8_t *)t23 + (uintptr_t)t25 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(t29));
                            gm_node *pn31 = gm_find(cx, 993381376);
                            if (!pn31) gm_trap("no handler installed for effect `Yield`", gm_src3d0v42kavhv7, 210, 13);
                            gm_b0_1 t32;
                            t32 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))pn31->clauses[0])(pn31->env, pn31->hctx, pn31, t30);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t33 = gm_l5;
                            uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
                            if (o35) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 211, 21);
                            uint64_t t36 = r34;
                            gm_l2 = t36;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src3d0v42kavhv7, 208, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t37 = gm_l4;
            uint64_t r38; bool o39 = __builtin_add_overflow(t37, ((uint64_t)1ULL), &r38);
            uint64_t t40 = r38;
            gm_l4 = t40;
        }
    }
gm_lb1:;
    void * t41 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t43 = gm_l2;
    uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t45 = (uintptr_t)t43;
    uint64_t t46 = (uintptr_t)t44;
    if (t45 > t46 || t46 > (uintptr_t)t42) gm_trap_slice(t45, t46, t42, gm_src3d0v42kavhv7, 214, 11);
    uint64_t t47 = ((uintptr_t)t44) - (uintptr_t)t43;
    gm_b16_8 t48;
    GM_ST(void *, (uint8_t *)&t48, (void *)(((uint8_t *)t41 + (uintptr_t)t43 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(t47));
    gm_node *pn49 = gm_find(cx, 993381376);
    if (!pn49) gm_trap("no handler installed for effect `Yield`", gm_src3d0v42kavhv7, 214, 5);
    gm_b0_1 t50;
    t50 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))pn49->clauses[0])(pn49->env, pn49->hctx, pn49, t48);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_any_6nsc54n_se8fs4l(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_any_6nsc54n F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* seps */
    uint64_t gm_l2; /* start */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK(&F, 349u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l6;
    gm_tf5srh4mp4b3i gm_l7;
    gm_l2 = ((uint64_t)0ULL);
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l3 = t10;
    {
        for (;;) {
            uint64_t t11 = gm_l4;
            uint64_t t12 = gm_l3;
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t14 = gm_l4;
                        gm_l5 = t14;
                        gm_b16_8 t15 = gm_l1;
                        void * t16 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t18 = gm_l5;
                        uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t16) + (uintptr_t)t18 * 1));
                        gm_tf5srh4mp4b3i t20 = gm_f_index_of_hdeg351(t15, t19);
                        gm_l7 = t20;
                        {
                            {
                                uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
                                if (t21) {
                                    goto gm_lb7;
                                }
                                gm_l6 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l6 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_src3d0v42kavhv7, 209, 12);
                        }
gm_lb6:;
                        uint8_t t22 = gm_l6;
                        if (t22) {
                            void * t23 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t25 = gm_l2;
                            uint64_t t26 = gm_l5;
                            uint64_t t27 = (uintptr_t)t25;
                            uint64_t t28 = (uintptr_t)t26;
                            if (t27 > t28 || t28 > (uintptr_t)t24) gm_trap_slice(t27, t28, t24, gm_src3d0v42kavhv7, 210, 19);
                            uint64_t t29 = ((uintptr_t)t26) - (uintptr_t)t25;
                            gm_b16_8 t30;
                            GM_ST(void *, (uint8_t *)&t30, (void *)(((uint8_t *)t23 + (uintptr_t)t25 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(t29));
                            gm_b0_1 t31 = gm_f_for_body_v9rrumf(cx->env, cx->hctx, cx, t30);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t32 = gm_l5;
                            uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
                            if (o34) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 211, 21);
                            uint64_t t35 = r33;
                            gm_l2 = t35;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src3d0v42kavhv7, 208, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t36 = gm_l4;
            uint64_t r37; bool o38 = __builtin_add_overflow(t36, ((uint64_t)1ULL), &r37);
            uint64_t t39 = r37;
            gm_l4 = t39;
        }
    }
gm_lb1:;
    void * t40 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t42 = gm_l2;
    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t44 = (uintptr_t)t42;
    uint64_t t45 = (uintptr_t)t43;
    if (t44 > t45 || t45 > (uintptr_t)t41) gm_trap_slice(t44, t45, t41, gm_src3d0v42kavhv7, 214, 11);
    uint64_t t46 = ((uintptr_t)t43) - (uintptr_t)t42;
    gm_b16_8 t47;
    GM_ST(void *, (uint8_t *)&t47, (void *)(((uint8_t *)t40 + (uintptr_t)t42 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(t46));
    gm_b0_1 t48 = gm_f_for_body_v9rrumf(cx->env, cx->hctx, cx, t47);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_obtinjv F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l0;
        gm_node *pn10 = gm_find(cx, 993381376);
        if (!pn10) gm_trap("no handler installed for effect `Yield`", gm_src3d0v42kavhv7, 188, 9);
        gm_b0_1 t11;
        t11 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))pn10->clauses[0])(pn10->env, pn10->hctx, pn10, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t12 = gm_l0;
    gm_l2 = t12;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        gm_b16_8 t13 = gm_l2;
                        gm_b16_8 t14 = gm_l1;
                        gm_tf5srh4mp4b3i t15 = gm_f_find_nab29co(t13, t14);
                        gm_l4 = t15;
                        uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                        if (!t16) {
                            goto gm_lb5;
                        }
                        uint64_t t17 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                        gm_l3 = t17;
                        void * t18 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t20 = gm_l3;
                        uint64_t t21 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t22 = (uintptr_t)t20;
                        if (t21 > t22 || t22 > (uintptr_t)t19) gm_trap_slice(t21, t22, t19, gm_src3d0v42kavhv7, 194, 19);
                        uint64_t t23 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t24;
                        GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
                        gm_node *pn25 = gm_find(cx, 993381376);
                        if (!pn25) gm_trap("no handler installed for effect `Yield`", gm_src3d0v42kavhv7, 194, 13);
                        gm_b0_1 t26;
                        t26 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))pn25->clauses[0])(pn25->env, pn25->hctx, pn25, t24);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t27 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t29 = gm_l3;
                        uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r31; bool o32 = __builtin_add_overflow(t29, t30, &r31);
                        if (o32) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 195, 25);
                        uint64_t t33 = r31;
                        uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t35 = (uintptr_t)t33;
                        uint64_t t36 = (uintptr_t)t34;
                        if (t35 > t36 || t36 > (uintptr_t)t28) gm_trap_slice(t35, t36, t28, gm_src3d0v42kavhv7, 195, 20);
                        uint64_t t37 = ((uintptr_t)t34) - (uintptr_t)t33;
                        gm_b16_8 t38;
                        GM_ST(void *, (uint8_t *)&t38, (void *)(((uint8_t *)t27 + (uintptr_t)t33 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(t37));
                        gm_l2 = t38;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_b16_8 t39 = gm_l2;
                    gm_node *pn40 = gm_find(cx, 993381376);
                    if (!pn40) gm_trap("no handler installed for effect `Yield`", gm_src3d0v42kavhv7, 197, 13);
                    gm_b0_1 t41;
                    t41 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))pn40->clauses[0])(pn40->env, pn40->hctx, pn40, t39);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s0tmdhh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_obtinjv F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l0;
        gm_b0_1 t10 = gm_f_for_body_n4d1tmm(cx->env, cx->hctx, cx, t9);
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l2;
                        gm_b16_8 t13 = gm_l1;
                        gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
                        gm_l4 = t14;
                        uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                        if (!t15) {
                            goto gm_lb5;
                        }
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                        gm_l3 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l3;
                        uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t21 = (uintptr_t)t19;
                        if (t20 > t21 || t21 > (uintptr_t)t18) gm_trap_slice(t20, t21, t18, gm_src3d0v42kavhv7, 194, 19);
                        uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t23;
                        GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                        gm_b0_1 t24 = gm_f_for_body_n4d1tmm(cx->env, cx->hctx, cx, t23);
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 195, 25);
                        uint64_t t31 = r29;
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = (uintptr_t)t31;
                        uint64_t t34 = (uintptr_t)t32;
                        if (t33 > t34 || t34 > (uintptr_t)t26) gm_trap_slice(t33, t34, t26, gm_src3d0v42kavhv7, 195, 20);
                        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t25 + (uintptr_t)t31 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                        gm_l2 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_b16_8 t37 = gm_l2;
                    gm_b0_1 t38 = gm_f_for_body_n4d1tmm(cx->env, cx->hctx, cx, t37);
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s0v7938(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_obtinjv F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l0;
        gm_b0_1 t10 = gm_f_for_body_25s43ua(cx->env, cx->hctx, cx, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l2;
                        gm_b16_8 t13 = gm_l1;
                        gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
                        gm_l4 = t14;
                        uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                        if (!t15) {
                            goto gm_lb5;
                        }
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                        gm_l3 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l3;
                        uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t21 = (uintptr_t)t19;
                        if (t20 > t21 || t21 > (uintptr_t)t18) gm_trap_slice(t20, t21, t18, gm_src3d0v42kavhv7, 194, 19);
                        uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t23;
                        GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                        gm_b0_1 t24 = gm_f_for_body_25s43ua(cx->env, cx->hctx, cx, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 195, 25);
                        uint64_t t31 = r29;
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = (uintptr_t)t31;
                        uint64_t t34 = (uintptr_t)t32;
                        if (t33 > t34 || t34 > (uintptr_t)t26) gm_trap_slice(t33, t34, t26, gm_src3d0v42kavhv7, 195, 20);
                        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t25 + (uintptr_t)t31 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                        gm_l2 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_b16_8 t37 = gm_l2;
                    gm_b0_1 t38 = gm_f_for_body_25s43ua(cx->env, cx->hctx, cx, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s1om374(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_obtinjv F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l0;
        gm_b0_1 t10 = gm_f_for_body_e61ld42(cx->env, cx->hctx, cx, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l2;
                        gm_b16_8 t13 = gm_l1;
                        gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
                        gm_l4 = t14;
                        uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                        if (!t15) {
                            goto gm_lb5;
                        }
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                        gm_l3 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l3;
                        uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t21 = (uintptr_t)t19;
                        if (t20 > t21 || t21 > (uintptr_t)t18) gm_trap_slice(t20, t21, t18, gm_src3d0v42kavhv7, 194, 19);
                        uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t23;
                        GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                        gm_b0_1 t24 = gm_f_for_body_e61ld42(cx->env, cx->hctx, cx, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 195, 25);
                        uint64_t t31 = r29;
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = (uintptr_t)t31;
                        uint64_t t34 = (uintptr_t)t32;
                        if (t33 > t34 || t34 > (uintptr_t)t26) gm_trap_slice(t33, t34, t26, gm_src3d0v42kavhv7, 195, 20);
                        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t25 + (uintptr_t)t31 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                        gm_l2 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_b16_8 t37 = gm_l2;
                    gm_b0_1 t38 = gm_f_for_body_e61ld42(cx->env, cx->hctx, cx, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s44sj5s(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_obtinjv F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l0;
        gm_b0_1 t10 = gm_f_for_body_8jjs01b(cx->env, cx->hctx, cx, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l2;
                        gm_b16_8 t13 = gm_l1;
                        gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
                        gm_l4 = t14;
                        uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                        if (!t15) {
                            goto gm_lb5;
                        }
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                        gm_l3 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l3;
                        uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t21 = (uintptr_t)t19;
                        if (t20 > t21 || t21 > (uintptr_t)t18) gm_trap_slice(t20, t21, t18, gm_src3d0v42kavhv7, 194, 19);
                        uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t23;
                        GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                        gm_b0_1 t24 = gm_f_for_body_8jjs01b(cx->env, cx->hctx, cx, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 195, 25);
                        uint64_t t31 = r29;
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = (uintptr_t)t31;
                        uint64_t t34 = (uintptr_t)t32;
                        if (t33 > t34 || t34 > (uintptr_t)t26) gm_trap_slice(t33, t34, t26, gm_src3d0v42kavhv7, 195, 20);
                        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t25 + (uintptr_t)t31 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                        gm_l2 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_b16_8 t37 = gm_l2;
                    gm_b0_1 t38 = gm_f_for_body_8jjs01b(cx->env, cx->hctx, cx, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s5hgl7n(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_obtinjv F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l0;
        gm_b0_1 t10 = gm_f_for_body_kocuepv(cx->env, cx->hctx, cx, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l2;
                        gm_b16_8 t13 = gm_l1;
                        gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
                        gm_l4 = t14;
                        uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                        if (!t15) {
                            goto gm_lb5;
                        }
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                        gm_l3 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l3;
                        uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t21 = (uintptr_t)t19;
                        if (t20 > t21 || t21 > (uintptr_t)t18) gm_trap_slice(t20, t21, t18, gm_src3d0v42kavhv7, 194, 19);
                        uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t23;
                        GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                        gm_b0_1 t24 = gm_f_for_body_kocuepv(cx->env, cx->hctx, cx, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 195, 25);
                        uint64_t t31 = r29;
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = (uintptr_t)t31;
                        uint64_t t34 = (uintptr_t)t32;
                        if (t33 > t34 || t34 > (uintptr_t)t26) gm_trap_slice(t33, t34, t26, gm_src3d0v42kavhv7, 195, 20);
                        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t25 + (uintptr_t)t31 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                        gm_l2 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_b16_8 t37 = gm_l2;
                    gm_b0_1 t38 = gm_f_for_body_kocuepv(cx->env, cx->hctx, cx, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s76o7tg(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_obtinjv F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l0;
        gm_b0_1 t10 = gm_f_for_body_cbj68cn(cx->env, cx->hctx, cx, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l2;
                        gm_b16_8 t13 = gm_l1;
                        gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
                        gm_l4 = t14;
                        uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                        if (!t15) {
                            goto gm_lb5;
                        }
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                        gm_l3 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l3;
                        uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t21 = (uintptr_t)t19;
                        if (t20 > t21 || t21 > (uintptr_t)t18) gm_trap_slice(t20, t21, t18, gm_src3d0v42kavhv7, 194, 19);
                        uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t23;
                        GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                        gm_b0_1 t24 = gm_f_for_body_cbj68cn(cx->env, cx->hctx, cx, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 195, 25);
                        uint64_t t31 = r29;
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = (uintptr_t)t31;
                        uint64_t t34 = (uintptr_t)t32;
                        if (t33 > t34 || t34 > (uintptr_t)t26) gm_trap_slice(t33, t34, t26, gm_src3d0v42kavhv7, 195, 20);
                        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t25 + (uintptr_t)t31 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                        gm_l2 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_b16_8 t37 = gm_l2;
                    gm_b0_1 t38 = gm_f_for_body_cbj68cn(cx->env, cx->hctx, cx, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s7d377q(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_obtinjv F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l0;
        gm_b0_1 t10 = gm_f_for_body_vgf3305(cx->env, cx->hctx, cx, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l2;
                        gm_b16_8 t13 = gm_l1;
                        gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
                        gm_l4 = t14;
                        uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                        if (!t15) {
                            goto gm_lb5;
                        }
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                        gm_l3 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l3;
                        uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t21 = (uintptr_t)t19;
                        if (t20 > t21 || t21 > (uintptr_t)t18) gm_trap_slice(t20, t21, t18, gm_src3d0v42kavhv7, 194, 19);
                        uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t23;
                        GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                        gm_b0_1 t24 = gm_f_for_body_vgf3305(cx->env, cx->hctx, cx, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 195, 25);
                        uint64_t t31 = r29;
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = (uintptr_t)t31;
                        uint64_t t34 = (uintptr_t)t32;
                        if (t33 > t34 || t34 > (uintptr_t)t26) gm_trap_slice(t33, t34, t26, gm_src3d0v42kavhv7, 195, 20);
                        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t25 + (uintptr_t)t31 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                        gm_l2 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_b16_8 t37 = gm_l2;
                    gm_b0_1 t38 = gm_f_for_body_vgf3305(cx->env, cx->hctx, cx, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s7ptusf(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_obtinjv F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l0;
        gm_b0_1 t10 = gm_f_for_body_k71nruu(cx->env, cx->hctx, cx, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l2;
                        gm_b16_8 t13 = gm_l1;
                        gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
                        gm_l4 = t14;
                        uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                        if (!t15) {
                            goto gm_lb5;
                        }
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                        gm_l3 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l3;
                        uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t21 = (uintptr_t)t19;
                        if (t20 > t21 || t21 > (uintptr_t)t18) gm_trap_slice(t20, t21, t18, gm_src3d0v42kavhv7, 194, 19);
                        uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t23;
                        GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                        gm_b0_1 t24 = gm_f_for_body_k71nruu(cx->env, cx->hctx, cx, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 195, 25);
                        uint64_t t31 = r29;
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = (uintptr_t)t31;
                        uint64_t t34 = (uintptr_t)t32;
                        if (t33 > t34 || t34 > (uintptr_t)t26) gm_trap_slice(t33, t34, t26, gm_src3d0v42kavhv7, 195, 20);
                        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t25 + (uintptr_t)t31 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                        gm_l2 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_b16_8 t37 = gm_l2;
                    gm_b0_1 t38 = gm_f_for_body_k71nruu(cx->env, cx->hctx, cx, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s82016o(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_obtinjv F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l0;
        gm_b0_1 t10 = gm_f_for_body_i57ffpm(cx->env, cx->hctx, cx, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l2;
                        gm_b16_8 t13 = gm_l1;
                        gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
                        gm_l4 = t14;
                        uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                        if (!t15) {
                            goto gm_lb5;
                        }
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                        gm_l3 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l3;
                        uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t21 = (uintptr_t)t19;
                        if (t20 > t21 || t21 > (uintptr_t)t18) gm_trap_slice(t20, t21, t18, gm_src3d0v42kavhv7, 194, 19);
                        uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t23;
                        GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                        gm_b0_1 t24 = gm_f_for_body_i57ffpm(cx->env, cx->hctx, cx, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 195, 25);
                        uint64_t t31 = r29;
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = (uintptr_t)t31;
                        uint64_t t34 = (uintptr_t)t32;
                        if (t33 > t34 || t34 > (uintptr_t)t26) gm_trap_slice(t33, t34, t26, gm_src3d0v42kavhv7, 195, 20);
                        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t25 + (uintptr_t)t31 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                        gm_l2 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_b16_8 t37 = gm_l2;
                    gm_b0_1 t38 = gm_f_for_body_i57ffpm(cx->env, cx->hctx, cx, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s8m2rsv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_obtinjv F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l0;
        gm_b0_1 t10 = gm_f_for_body_1avb45k(cx->env, cx->hctx, cx, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l2;
                        gm_b16_8 t13 = gm_l1;
                        gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
                        gm_l4 = t14;
                        uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                        if (!t15) {
                            goto gm_lb5;
                        }
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                        gm_l3 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l3;
                        uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t21 = (uintptr_t)t19;
                        if (t20 > t21 || t21 > (uintptr_t)t18) gm_trap_slice(t20, t21, t18, gm_src3d0v42kavhv7, 194, 19);
                        uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t23;
                        GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                        gm_b0_1 t24 = gm_f_for_body_1avb45k(cx->env, cx->hctx, cx, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 195, 25);
                        uint64_t t31 = r29;
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = (uintptr_t)t31;
                        uint64_t t34 = (uintptr_t)t32;
                        if (t33 > t34 || t34 > (uintptr_t)t26) gm_trap_slice(t33, t34, t26, gm_src3d0v42kavhv7, 195, 20);
                        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t25 + (uintptr_t)t31 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                        gm_l2 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_b16_8 t37 = gm_l2;
                    gm_b0_1 t38 = gm_f_for_body_1avb45k(cx->env, cx->hctx, cx, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_sbt8562(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_obtinjv F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l0;
        gm_b0_1 t10 = gm_f_for_body_hb9k0f9(cx->env, cx->hctx, cx, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l2;
                        gm_b16_8 t13 = gm_l1;
                        gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
                        gm_l4 = t14;
                        uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                        if (!t15) {
                            goto gm_lb5;
                        }
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                        gm_l3 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l3;
                        uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t21 = (uintptr_t)t19;
                        if (t20 > t21 || t21 > (uintptr_t)t18) gm_trap_slice(t20, t21, t18, gm_src3d0v42kavhv7, 194, 19);
                        uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t23;
                        GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                        gm_b0_1 t24 = gm_f_for_body_hb9k0f9(cx->env, cx->hctx, cx, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 195, 25);
                        uint64_t t31 = r29;
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = (uintptr_t)t31;
                        uint64_t t34 = (uintptr_t)t32;
                        if (t33 > t34 || t34 > (uintptr_t)t26) gm_trap_slice(t33, t34, t26, gm_src3d0v42kavhv7, 195, 20);
                        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t25 + (uintptr_t)t31 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                        gm_l2 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_b16_8 t37 = gm_l2;
                    gm_b0_1 t38 = gm_f_for_body_hb9k0f9(cx->env, cx->hctx, cx, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_shbdnkf(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_obtinjv F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l0;
        gm_b0_1 t10 = gm_f_for_body_g303nmp(cx->env, cx->hctx, cx, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l2;
                        gm_b16_8 t13 = gm_l1;
                        gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
                        gm_l4 = t14;
                        uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                        if (!t15) {
                            goto gm_lb5;
                        }
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                        gm_l3 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l3;
                        uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t21 = (uintptr_t)t19;
                        if (t20 > t21 || t21 > (uintptr_t)t18) gm_trap_slice(t20, t21, t18, gm_src3d0v42kavhv7, 194, 19);
                        uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t23;
                        GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                        gm_b0_1 t24 = gm_f_for_body_g303nmp(cx->env, cx->hctx, cx, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 195, 25);
                        uint64_t t31 = r29;
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = (uintptr_t)t31;
                        uint64_t t34 = (uintptr_t)t32;
                        if (t33 > t34 || t34 > (uintptr_t)t26) gm_trap_slice(t33, t34, t26, gm_src3d0v42kavhv7, 195, 20);
                        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t25 + (uintptr_t)t31 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                        gm_l2 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_b16_8 t37 = gm_l2;
                    gm_b0_1 t38 = gm_f_for_body_g303nmp(cx->env, cx->hctx, cx, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_sq2k3vc(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_obtinjv F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l0;
        gm_b0_1 t10 = gm_f_for_body_g9kn84c(cx->env, cx->hctx, cx, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l2;
                        gm_b16_8 t13 = gm_l1;
                        gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
                        gm_l4 = t14;
                        uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                        if (!t15) {
                            goto gm_lb5;
                        }
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                        gm_l3 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l3;
                        uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t21 = (uintptr_t)t19;
                        if (t20 > t21 || t21 > (uintptr_t)t18) gm_trap_slice(t20, t21, t18, gm_src3d0v42kavhv7, 194, 19);
                        uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t23;
                        GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                        gm_b0_1 t24 = gm_f_for_body_g9kn84c(cx->env, cx->hctx, cx, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 195, 25);
                        uint64_t t31 = r29;
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = (uintptr_t)t31;
                        uint64_t t34 = (uintptr_t)t32;
                        if (t33 > t34 || t34 > (uintptr_t)t26) gm_trap_slice(t33, t34, t26, gm_src3d0v42kavhv7, 195, 20);
                        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t25 + (uintptr_t)t31 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                        gm_l2 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_b16_8 t37 = gm_l2;
                    gm_b0_1 t38 = gm_f_for_body_g9kn84c(cx->env, cx->hctx, cx, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_srbe6jg(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_obtinjv F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l0;
        gm_b0_1 t10 = gm_f_for_body_9un13vc(cx->env, cx->hctx, cx, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l2;
                        gm_b16_8 t13 = gm_l1;
                        gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
                        gm_l4 = t14;
                        uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                        if (!t15) {
                            goto gm_lb5;
                        }
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                        gm_l3 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l3;
                        uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t21 = (uintptr_t)t19;
                        if (t20 > t21 || t21 > (uintptr_t)t18) gm_trap_slice(t20, t21, t18, gm_src3d0v42kavhv7, 194, 19);
                        uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t23;
                        GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                        gm_b0_1 t24 = gm_f_for_body_9un13vc(cx->env, cx->hctx, cx, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 195, 25);
                        uint64_t t31 = r29;
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = (uintptr_t)t31;
                        uint64_t t34 = (uintptr_t)t32;
                        if (t33 > t34 || t34 > (uintptr_t)t26) gm_trap_slice(t33, t34, t26, gm_src3d0v42kavhv7, 195, 20);
                        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t25 + (uintptr_t)t31 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                        gm_l2 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_b16_8 t37 = gm_l2;
                    gm_b0_1 t38 = gm_f_for_body_9un13vc(cx->env, cx->hctx, cx, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_st26gm6(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_obtinjv F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l0;
        gm_b0_1 t10 = gm_f_for_body_g88hj6k(cx->env, cx->hctx, cx, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l2;
                        gm_b16_8 t13 = gm_l1;
                        gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
                        gm_l4 = t14;
                        uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                        if (!t15) {
                            goto gm_lb5;
                        }
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                        gm_l3 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l3;
                        uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t21 = (uintptr_t)t19;
                        if (t20 > t21 || t21 > (uintptr_t)t18) gm_trap_slice(t20, t21, t18, gm_src3d0v42kavhv7, 194, 19);
                        uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t23;
                        GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                        gm_b0_1 t24 = gm_f_for_body_g88hj6k(cx->env, cx->hctx, cx, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 195, 25);
                        uint64_t t31 = r29;
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = (uintptr_t)t31;
                        uint64_t t34 = (uintptr_t)t32;
                        if (t33 > t34 || t34 > (uintptr_t)t26) gm_trap_slice(t33, t34, t26, gm_src3d0v42kavhv7, 195, 20);
                        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t25 + (uintptr_t)t31 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                        gm_l2 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_b16_8 t37 = gm_l2;
                    gm_b0_1 t38 = gm_f_for_body_g88hj6k(cx->env, cx->hctx, cx, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_st80pr1(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_obtinjv F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l0;
        gm_b0_1 t10 = gm_f_for_body_1vrv15m(cx->env, cx->hctx, cx, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l2;
                        gm_b16_8 t13 = gm_l1;
                        gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
                        gm_l4 = t14;
                        uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                        if (!t15) {
                            goto gm_lb5;
                        }
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                        gm_l3 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l3;
                        uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t21 = (uintptr_t)t19;
                        if (t20 > t21 || t21 > (uintptr_t)t18) gm_trap_slice(t20, t21, t18, gm_src3d0v42kavhv7, 194, 19);
                        uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t23;
                        GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                        gm_b0_1 t24 = gm_f_for_body_1vrv15m(cx->env, cx->hctx, cx, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 195, 25);
                        uint64_t t31 = r29;
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = (uintptr_t)t31;
                        uint64_t t34 = (uintptr_t)t32;
                        if (t33 > t34 || t34 > (uintptr_t)t26) gm_trap_slice(t33, t34, t26, gm_src3d0v42kavhv7, 195, 20);
                        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t25 + (uintptr_t)t31 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                        gm_l2 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_b16_8 t37 = gm_l2;
                    gm_b0_1 t38 = gm_f_for_body_1vrv15m(cx->env, cx->hctx, cx, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_stnipdi(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_obtinjv F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l0;
        gm_b0_1 t10 = gm_f_for_body_m8t719h(cx->env, cx->hctx, cx, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l2;
                        gm_b16_8 t13 = gm_l1;
                        gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
                        gm_l4 = t14;
                        uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                        if (!t15) {
                            goto gm_lb5;
                        }
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                        gm_l3 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l3;
                        uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t21 = (uintptr_t)t19;
                        if (t20 > t21 || t21 > (uintptr_t)t18) gm_trap_slice(t20, t21, t18, gm_src3d0v42kavhv7, 194, 19);
                        uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t23;
                        GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                        gm_b0_1 t24 = gm_f_for_body_m8t719h(cx->env, cx->hctx, cx, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 195, 25);
                        uint64_t t31 = r29;
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = (uintptr_t)t31;
                        uint64_t t34 = (uintptr_t)t32;
                        if (t33 > t34 || t34 > (uintptr_t)t26) gm_trap_slice(t33, t34, t26, gm_src3d0v42kavhv7, 195, 20);
                        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t25 + (uintptr_t)t31 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                        gm_l2 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_b16_8 t37 = gm_l2;
                    gm_b0_1 t38 = gm_f_for_body_m8t719h(cx->env, cx->hctx, cx, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_sug6v1g(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_obtinjv F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l0;
        gm_b0_1 t10 = gm_f_for_body_h2goq9u(cx->env, cx->hctx, cx, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l2;
                        gm_b16_8 t13 = gm_l1;
                        gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
                        gm_l4 = t14;
                        uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                        if (!t15) {
                            goto gm_lb5;
                        }
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                        gm_l3 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l3;
                        uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t21 = (uintptr_t)t19;
                        if (t20 > t21 || t21 > (uintptr_t)t18) gm_trap_slice(t20, t21, t18, gm_src3d0v42kavhv7, 194, 19);
                        uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t23;
                        GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                        gm_b0_1 t24 = gm_f_for_body_h2goq9u(cx->env, cx->hctx, cx, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 195, 25);
                        uint64_t t31 = r29;
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = (uintptr_t)t31;
                        uint64_t t34 = (uintptr_t)t32;
                        if (t33 > t34 || t34 > (uintptr_t)t26) gm_trap_slice(t33, t34, t26, gm_src3d0v42kavhv7, 195, 20);
                        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t25 + (uintptr_t)t31 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                        gm_l2 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_b16_8 t37 = gm_l2;
                    gm_b0_1 t38 = gm_f_for_body_h2goq9u(cx->env, cx->hctx, cx, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_sumnih7(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_obtinjv F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l0;
        gm_b0_1 t10 = gm_f_for_body_6ji90d8(cx->env, cx->hctx, cx, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l2;
                        gm_b16_8 t13 = gm_l1;
                        gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
                        gm_l4 = t14;
                        uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                        if (!t15) {
                            goto gm_lb5;
                        }
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                        gm_l3 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l3;
                        uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t21 = (uintptr_t)t19;
                        if (t20 > t21 || t21 > (uintptr_t)t18) gm_trap_slice(t20, t21, t18, gm_src3d0v42kavhv7, 194, 19);
                        uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t23;
                        GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                        gm_b0_1 t24 = gm_f_for_body_6ji90d8(cx->env, cx->hctx, cx, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 195, 25);
                        uint64_t t31 = r29;
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = (uintptr_t)t31;
                        uint64_t t34 = (uintptr_t)t32;
                        if (t33 > t34 || t34 > (uintptr_t)t26) gm_trap_slice(t33, t34, t26, gm_src3d0v42kavhv7, 195, 20);
                        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t25 + (uintptr_t)t31 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                        gm_l2 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_b16_8 t37 = gm_l2;
                    gm_b0_1 t38 = gm_f_for_body_6ji90d8(cx->env, cx->hctx, cx, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_sut5g99(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_obtinjv F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l0;
        gm_b0_1 t10 = gm_f_for_body_5dma72c(cx->env, cx->hctx, cx, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l2;
                        gm_b16_8 t13 = gm_l1;
                        gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
                        gm_l4 = t14;
                        uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                        if (!t15) {
                            goto gm_lb5;
                        }
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                        gm_l3 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l3;
                        uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t21 = (uintptr_t)t19;
                        if (t20 > t21 || t21 > (uintptr_t)t18) gm_trap_slice(t20, t21, t18, gm_src3d0v42kavhv7, 194, 19);
                        uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t23;
                        GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                        gm_b0_1 t24 = gm_f_for_body_5dma72c(cx->env, cx->hctx, cx, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 195, 25);
                        uint64_t t31 = r29;
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = (uintptr_t)t31;
                        uint64_t t34 = (uintptr_t)t32;
                        if (t33 > t34 || t34 > (uintptr_t)t26) gm_trap_slice(t33, t34, t26, gm_src3d0v42kavhv7, 195, 20);
                        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t25 + (uintptr_t)t31 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                        gm_l2 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_b16_8 t37 = gm_l2;
                    gm_b0_1 t38 = gm_f_for_body_5dma72c(cx->env, cx->hctx, cx, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_svmmoet(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_split_obtinjv F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    gm_b16_8 gm_l2; /* rest */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l4;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l0;
        gm_b0_1 t10 = gm_f_for_body_i2koblr(cx->env, cx->hctx, cx, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l2;
                        gm_b16_8 t13 = gm_l1;
                        gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
                        gm_l4 = t14;
                        uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                        if (!t15) {
                            goto gm_lb5;
                        }
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                        gm_l3 = t16;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l3;
                        uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t21 = (uintptr_t)t19;
                        if (t20 > t21 || t21 > (uintptr_t)t18) gm_trap_slice(t20, t21, t18, gm_src3d0v42kavhv7, 194, 19);
                        uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t23;
                        GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                        gm_b0_1 t24 = gm_f_for_body_i2koblr(cx->env, cx->hctx, cx, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t27 = gm_l3;
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 195, 25);
                        uint64_t t31 = r29;
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = (uintptr_t)t31;
                        uint64_t t34 = (uintptr_t)t32;
                        if (t33 > t34 || t34 > (uintptr_t)t26) gm_trap_slice(t33, t34, t26, gm_src3d0v42kavhv7, 195, 20);
                        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t25 + (uintptr_t)t31 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                        gm_l2 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_b16_8 t37 = gm_l2;
                    gm_b0_1 t38 = gm_f_for_body_i2koblr(cx->env, cx->hctx, cx, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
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
inline __attribute__((aligned(4))) void gm_f_split_once_mqcu1ce(void *gm_out, gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_split_once_mqcu1ce F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* sep */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 297u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_tf5srh4mp4b3i t4 = gm_f_find_nab29co(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
        goto gm_fdone;
    }
    {
        void * t7 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t9 = gm_l2;
        uint64_t t10 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t11 = (uintptr_t)t9;
        if (t10 > t11 || t11 > (uintptr_t)t8) gm_trap_slice(t10, t11, t8, gm_src3d0v42kavhv7, 180, 21);
        uint64_t t12 = ((uintptr_t)t9) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(((uint8_t *)t7 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(t12));
        void * t14 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t16 = gm_l2;
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t r18; bool o19 = __builtin_add_overflow(t16, t17, &r18);
        if (o19) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 180, 39);
        uint64_t t20 = r18;
        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t22 = (uintptr_t)t20;
        uint64_t t23 = (uintptr_t)t21;
        if (t22 > t23 || t23 > (uintptr_t)t15) gm_trap_slice(t22, t23, t15, gm_src3d0v42kavhv7, 180, 37);
        uint64_t t24 = ((uintptr_t)t21) - (uintptr_t)t20;
        gm_b16_8 t25;
        GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t14 + (uintptr_t)t20 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
        gm_t6j6smj7qoctu t26;
        GM_ST(gm_b16_8, ((uint8_t *)&t26 + 0), t13);
        GM_ST(gm_b16_8, ((uint8_t *)&t26 + 16), t25);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 36, 0);
        GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out)), t26);
        ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out))[32] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_ttu09lij36f8c gm_f_split_once_mqcu1ce_c(gm_b16_8 a0, gm_b16_8 a1) { gm_ttu09lij36f8c gm_r; gm_f_split_once_mqcu1ce(&gm_r, a0, a1); return gm_r; }
inline __attribute__((aligned(4))) void gm_f_strip_prefix_b4949s8(void *gm_out, gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_strip_prefix_b4949s8 F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* prefix */
    GM_STACK_CHECK_SHALLOW(&F, 138u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    uint8_t t4 = gm_f_starts_with_6vvt01e(t2, t3);
    uint8_t t5 = (uint8_t)!t4;
    if (t5) {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    void * t6 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t10 = (uintptr_t)t8;
    uint64_t t11 = (uintptr_t)t9;
    if (t10 > t11 || t11 > (uintptr_t)t7) gm_trap_slice(t10, t11, t7, gm_src3d0v42kavhv7, 161, 12);
    uint64_t t12 = ((uintptr_t)t9) - (uintptr_t)t8;
    gm_b16_8 t13;
    GM_ST(void *, (uint8_t *)&t13, (void *)(((uint8_t *)t6 + (uintptr_t)t8 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(t12));
    GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t13);
    ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_th2lqbo77pvsc gm_f_strip_prefix_b4949s8_c(gm_b16_8 a0, gm_b16_8 a1) { gm_th2lqbo77pvsc gm_r; gm_f_strip_prefix_b4949s8(&gm_r, a0, a1); return gm_r; }
inline __attribute__((aligned(4))) void gm_f_strip_suffix_8155gbi(void *gm_out, gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_strip_suffix_8155gbi F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* suffix */
    GM_STACK_CHECK_SHALLOW(&F, 146u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    uint8_t t4 = gm_f_ends_with_biriu5l(t2, t3);
    uint8_t t5 = (uint8_t)!t4;
    if (t5) {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    void * t6 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t r10; bool o11 = __builtin_sub_overflow(t8, t9, &r10);
    if (o11) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 168, 17);
    uint64_t t12 = r10;
    uint64_t t13 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t14 = (uintptr_t)t12;
    if (t13 > t14 || t14 > (uintptr_t)t7) gm_trap_slice(t13, t14, t7, gm_src3d0v42kavhv7, 168, 12);
    uint64_t t15 = ((uintptr_t)t12) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t16;
    GM_ST(void *, (uint8_t *)&t16, (void *)(((uint8_t *)t6 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(t15));
    GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t16);
    ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_th2lqbo77pvsc gm_f_strip_suffix_8155gbi_c(gm_b16_8 a0, gm_b16_8 a1) { gm_th2lqbo77pvsc gm_r; gm_f_strip_suffix_8155gbi(&gm_r, a0, a1); return gm_r; }
inline __attribute__((aligned(4))) void gm_f_trim_decimal_56e5p3i(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_trim_decimal_56e5p3i F;
    void * gm_l0; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 116u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        for (;;) {
            void * t5 = gm_l0;
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 800));
            uint8_t t7 = (t6 > ((uint64_t)0ULL));
            if (!t7) {
                goto gm_lb1;
            }
            void * t8 = gm_l0;
            void * t9 = gm_l0;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 800));
            uint64_t r11; bool o12 = __builtin_sub_overflow(t10, ((uint64_t)1ULL), &r11);
            if (o12) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 473, 28);
            uint64_t t13 = r11;
            if ((uintptr_t)t13 >= (uintptr_t)(((uint64_t)800ULL))) gm_trap_index((uintptr_t)t13, ((uint64_t)800ULL), gm_src3d0v42kavhv7, 473, 24);
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t8) + (uintptr_t)t13 * 1));
            uint8_t t15 = ((t14 == ((uint8_t)0ULL)));
            if (!t15) {
                goto gm_lb1;
            }
            {
                void * t16 = gm_l0;
                void * t17 = gm_l0;
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)t17) + 800));
                uint64_t r19; bool o20 = __builtin_sub_overflow(t18, ((uint64_t)1ULL), &r19);
                if (o20) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 473, 45);
                uint64_t t21 = r19;
                GM_ST(uint64_t, (((uint8_t *)t16) + 800), t21);
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t22 = gm_l0;
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 800));
    uint8_t t24 = ((t23 == ((uint64_t)0ULL)));
    if (t24) {
        void * t25 = gm_l0;
        GM_ST(int64_t, (((uint8_t *)t25) + 808), ((int64_t)0LL));
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_end_6sjv6rg(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_trim_end_6sjv6rg F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 187u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l1 = t5;
    {
        for (;;) {
            uint64_t t6 = gm_l1;
            uint8_t t7 = (t6 > ((uint64_t)0ULL));
            if (!t7) {
                goto gm_lb1;
            }
            void * t8 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t10 = gm_l1;
            uint64_t r11; bool o12 = __builtin_sub_overflow(t10, ((uint64_t)1ULL), &r11);
            if (o12) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 46, 38);
            uint64_t t13 = r11;
            if ((uintptr_t)t13 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t13, t9, gm_src3d0v42kavhv7, 46, 36);
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t8) + (uintptr_t)t13 * 1));
            uint8_t t15 = gm_f_is_space_uen38t5(t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                uint64_t t16 = gm_l1;
                uint64_t r17; bool o18 = __builtin_sub_overflow(t16, ((uint64_t)1ULL), &r17);
                if (o18) gm_trap("integer overflow in `-`", gm_src3d0v42kavhv7, 46, 48);
                uint64_t t19 = r17;
                gm_l1 = t19;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t20 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t22 = gm_l1;
    uint64_t t23 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t24 = (uintptr_t)t22;
    if (t23 > t24 || t24 > (uintptr_t)t21) gm_trap_slice(t23, t24, t21, gm_src3d0v42kavhv7, 47, 12);
    uint64_t t25 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    F.ret = t26;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_trim_fdrfe6i(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_start_179crak(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_trim_start_179crak F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 187u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t5 = gm_l1;
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t7 = (t5 < t6);
            if (!t7) {
                goto gm_lb1;
            }
            void * t8 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t10 = gm_l1;
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t8) + (uintptr_t)t10 * 1));
            uint8_t t12 = gm_f_is_space_uen38t5(t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                uint64_t r14; bool o15 = __builtin_add_overflow(t13, ((uint64_t)1ULL), &r14);
                if (o15) gm_trap("integer overflow in `+`", gm_src3d0v42kavhv7, 38, 48);
                uint64_t t16 = r14;
                gm_l1 = t16;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t19 = gm_l1;
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t21 = (uintptr_t)t19;
    uint64_t t22 = (uintptr_t)t20;
    if (t21 > t22 || t22 > (uintptr_t)t18) gm_trap_slice(t21, t22, t18, gm_src3d0v42kavhv7, 39, 12);
    uint64_t t23 = ((uintptr_t)t20) - (uintptr_t)t19;
    gm_b16_8 t24;
    GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t17 + (uintptr_t)t19 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
    F.ret = t24;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
