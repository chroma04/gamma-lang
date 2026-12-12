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
typedef struct gm_cs9ufftihtbpo2 { uint32_t f0; uint32_t f1; } gm_cs9ufftihtbpo2;
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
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
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_cs9ufftihtbpo2) == 8 && _Alignof(gm_cs9ufftihtbpo2) == 4 && offsetof(gm_cs9ufftihtbpo2, f0) == 0 && offsetof(gm_cs9ufftihtbpo2, f1) == 4, "layout of `LineCol`");
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_t5v0c8ia6a5mo;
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
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tbgd14esf0jvi;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tgabaikr08mjg;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; } gm_thsh8t5u55gps;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; } gm_tplpbqf3duvn3;
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_ts78ca2amthgu;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `([]u8, string, string, string)`");
typedef struct { gm_tbgd14esf0jvi a[2]; } gm_t0vh9i8m50f41;
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t5v0c8ia6a5mo) == 56 && _Alignof(gm_t5v0c8ia6a5mo) == 8 && offsetof(gm_t5v0c8ia6a5mo, f0) == 0 && offsetof(gm_t5v0c8ia6a5mo, f1) == 16 && offsetof(gm_t5v0c8ia6a5mo, f2) == 20 && offsetof(gm_t5v0c8ia6a5mo, f3) == 32 && offsetof(gm_t5v0c8ia6a5mo, f4) == 40 && offsetof(gm_t5v0c8ia6a5mo, f5) == 48, "layout of `ParamInfo`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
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
typedef struct { uint64_t f0; gm_tf1bjg81u0glv f1; } gm_td38of7a349nj;
typedef struct { gm_trqfvmjtt4sij f0; gm_trqfvmjtt4sij f1; } gm_td7pkamr64l0c;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(usize, string)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tgabaikr08mjg) == 40 && _Alignof(gm_tgabaikr08mjg) == 8 && offsetof(gm_tgabaikr08mjg, f0) == 0 && offsetof(gm_tgabaikr08mjg, f1) == 16 && offsetof(gm_tgabaikr08mjg, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
typedef struct { uint64_t f0; gm_t5v0c8ia6a5mo f1; } gm_tgsvmddj3e85e;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thsh8t5u55gps) == 20 && _Alignof(gm_thsh8t5u55gps) == 4 && offsetof(gm_thsh8t5u55gps, f0) == 0 && offsetof(gm_thsh8t5u55gps, f1) == 4 && offsetof(gm_thsh8t5u55gps, f2) == 8, "layout of `(from: Ty, to: Ty, span: Span)`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
typedef struct { gm_b16_8 f0; gm_trqfvmjtt4sij f1; } gm_tl7hpf5nlilqq;
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
_Static_assert(sizeof(gm_tplpbqf3duvn3) == 8 && _Alignof(gm_tplpbqf3duvn3) == 4 && offsetof(gm_tplpbqf3duvn3, f0) == 0 && offsetof(gm_tplpbqf3duvn3, f1) == 4, "layout of `WithSlot`");
typedef struct { gm_tiilmfd16v3fc f0; uint8_t f1; uint8_t pe[7]; } gm_tqu3m2l3n8mnc;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tbgd14esf0jvi v1; } f1; } gm_ts5t31j0bugq1;
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_ts78ca2amthgu) == 40 && _Alignof(gm_ts78ca2amthgu) == 8 && offsetof(gm_ts78ca2amthgu, f0) == 0 && offsetof(gm_ts78ca2amthgu, f1) == 8 && offsetof(gm_ts78ca2amthgu, f2) == 24, "layout of `(ty: Ty, name: string, span: Span)`");
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
_Static_assert(sizeof(gm_t0vh9i8m50f41) == 64 && _Alignof(gm_t0vh9i8m50f41) == 8 && offsetof(gm_t0vh9i8m50f41, a) == 0, "layout of `[2]Edit`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; uint32_t v17; gm_tnpifv20irnph v18; uint32_t v19; } f1; } gm_t53at80pfdus3;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t9q8lhljes74c) == 32 && _Alignof(gm_t9q8lhljes74c) == 8 && offsetof(gm_t9q8lhljes74c, f0) == 0 && offsetof(gm_t9q8lhljes74c, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
typedef struct { gm_ts5t31j0bugq1 f0; uint8_t f1; uint8_t pe[7]; } gm_tck5nas0nf5v8;
_Static_assert(sizeof(gm_td38of7a349nj) == 32 && _Alignof(gm_td38of7a349nj) == 8 && offsetof(gm_td38of7a349nj, f0) == 0 && offsetof(gm_td38of7a349nj, f1) == 8, "layout of `(usize, IterPre)`");
_Static_assert(sizeof(gm_td7pkamr64l0c) == 80 && _Alignof(gm_td7pkamr64l0c) == 8 && offsetof(gm_td7pkamr64l0c, f0) == 0 && offsetof(gm_td7pkamr64l0c, f1) == 40, "layout of `(q: List(u32), r: List(u32))`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
_Static_assert(sizeof(gm_tgsvmddj3e85e) == 64 && _Alignof(gm_tgsvmddj3e85e) == 8 && offsetof(gm_tgsvmddj3e85e, f0) == 0 && offsetof(gm_tgsvmddj3e85e, f1) == 8, "layout of `(usize, ParamInfo)`");
typedef struct { gm_tbci5ospk5nnn f0; uint8_t f1; uint8_t pe[7]; } gm_thrdpodrs8pgt;
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t p2[4]; uint64_t f2; gm_b16_8 f3; gm_t88rcucg1b7uk f4; uint8_t p5[4]; gm_tnpifv20irnph f5; gm_b16_8 f6; gm_tqu3m2l3n8mnc f7; uint8_t f8; uint8_t p9[3]; gm_t9805qtonbsag f9; uint8_t p10[4]; uint64_t f10; gm_b16_8 f11; gm_b16_8 f12; gm_b16_8 f13; } gm_tl3kk5hlfr2df;
_Static_assert(sizeof(gm_tl7hpf5nlilqq) == 56 && _Alignof(gm_tl7hpf5nlilqq) == 8 && offsetof(gm_tl7hpf5nlilqq, f0) == 0 && offsetof(gm_tl7hpf5nlilqq, f1) == 16, "layout of `Fix`");
typedef struct { gm_tbci5ospk5nnn f0; gm_tbci5ospk5nnn f1; } gm_tngtuiuskn938;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; gm_t428ue2u3hf5g v1; } f1; } gm_toa2vhe3l4hfr;
_Static_assert(sizeof(gm_tqu3m2l3n8mnc) == 32 && _Alignof(gm_tqu3m2l3n8mnc) == 8 && offsetof(gm_tqu3m2l3n8mnc, f0) == 0 && offsetof(gm_tqu3m2l3n8mnc, f1) == 24, "layout of `?FnInstance`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_ts5t31j0bugq1) == 40 && _Alignof(gm_ts5t31j0bugq1) == 8 && offsetof(gm_ts5t31j0bugq1, f0) == 0 && offsetof(gm_ts5t31j0bugq1, f1) == 8, "layout of `Packed`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_t53at80pfdus3) == 56 && _Alignof(gm_t53at80pfdus3) == 8 && offsetof(gm_t53at80pfdus3, f0) == 0 && offsetof(gm_t53at80pfdus3, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tck5nas0nf5v8) == 48 && _Alignof(gm_tck5nas0nf5v8) == 8 && offsetof(gm_tck5nas0nf5v8, f0) == 0 && offsetof(gm_tck5nas0nf5v8, f1) == 40, "layout of `?Packed`");
typedef struct { uint64_t f0; gm_toa2vhe3l4hfr f1; } gm_tdr8bh2bm3fc8;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tjmgfr376jbv2 v11; void * v12; gm_t3mf58gv9kf3n v13; void * v14; gm_tlljg61a2ctgq v15; gm_t3mf58gv9kf3n v16; gm_tao63pk3r18v5 v17; gm_tioie2ju3q4ul v18; gm_tupk62cr6lbdu v19; void * v20; gm_tgtub0v94d5u5 v21; gm_tgtub0v94d5u5 v22; gm_tgtub0v94d5u5 v23; gm_t3mf58gv9kf3n v24; gm_t3mf58gv9kf3n v25; void * v26; void * v27; void * v28; void * v29; void * v30; gm_tpe1hv3fekn05 v31; void * v32; void * v33; gm_tibupt4dmcqai v34; void * v35; void * v36; void * v37; void * v38; void * v39; gm_t79rbdv4rafe5 v40; void * v41; gm_tchr52g0ema53 v42; gm_t1s75i08qtptd v43; gm_t3mf58gv9kf3n v44; gm_tet9guhev5r4u v45; } f1; } gm_tgred596vnmpr;
_Static_assert(sizeof(gm_thrdpodrs8pgt) == 56 && _Alignof(gm_thrdpodrs8pgt) == 8 && offsetof(gm_thrdpodrs8pgt, f0) == 0 && offsetof(gm_thrdpodrs8pgt, f1) == 48, "layout of `?Int`");
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; gm_tngtuiuskn938 v1; uint8_t v2; } f1; } gm_tkhefsnf04npe;
_Static_assert(sizeof(gm_tl3kk5hlfr2df) == 200 && _Alignof(gm_tl3kk5hlfr2df) == 8 && offsetof(gm_tl3kk5hlfr2df, f0) == 0 && offsetof(gm_tl3kk5hlfr2df, f1) == 16 && offsetof(gm_tl3kk5hlfr2df, f2) == 32 && offsetof(gm_tl3kk5hlfr2df, f3) == 40 && offsetof(gm_tl3kk5hlfr2df, f4) == 56 && offsetof(gm_tl3kk5hlfr2df, f5) == 64 && offsetof(gm_tl3kk5hlfr2df, f6) == 80 && offsetof(gm_tl3kk5hlfr2df, f7) == 96 && offsetof(gm_tl3kk5hlfr2df, f8) == 128 && offsetof(gm_tl3kk5hlfr2df, f9) == 132 && offsetof(gm_tl3kk5hlfr2df, f10) == 144 && offsetof(gm_tl3kk5hlfr2df, f11) == 152 && offsetof(gm_tl3kk5hlfr2df, f12) == 168 && offsetof(gm_tl3kk5hlfr2df, f13) == 184, "layout of `FnSig`");
_Static_assert(sizeof(gm_tngtuiuskn938) == 96 && _Alignof(gm_tngtuiuskn938) == 8 && offsetof(gm_tngtuiuskn938, f0) == 0 && offsetof(gm_tngtuiuskn938, f1) == 48, "layout of `Rat`");
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_toa2vhe3l4hfr) == 40 && _Alignof(gm_toa2vhe3l4hfr) == 8 && offsetof(gm_toa2vhe3l4hfr, f0) == 0 && offsetof(gm_toa2vhe3l4hfr, f1) == 8, "layout of `GenericArg`");
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tgred596vnmpr f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t5si4verbkncp;
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tkhefsnf04npe v1; uint32_t v2; gm_ts78ca2amthgu v3; gm_t88rcucg1b7uk v4; } f1; } gm_ta6d02vm4prht;
_Static_assert(sizeof(gm_tdr8bh2bm3fc8) == 48 && _Alignof(gm_tdr8bh2bm3fc8) == 8 && offsetof(gm_tdr8bh2bm3fc8, f0) == 0 && offsetof(gm_tdr8bh2bm3fc8, f1) == 8, "layout of `(usize, GenericArg)`");
_Static_assert(sizeof(gm_tgred596vnmpr) == 72 && _Alignof(gm_tgred596vnmpr) == 8 && offsetof(gm_tgred596vnmpr, f0) == 0 && offsetof(gm_tgred596vnmpr, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_tkhefsnf04npe) == 104 && _Alignof(gm_tkhefsnf04npe) == 8 && offsetof(gm_tkhefsnf04npe, f0) == 0 && offsetof(gm_tkhefsnf04npe, f1) == 8, "layout of `Untyped`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tkn42u7na3t81 v8; gm_t88rcucg1b7uk v9; gm_t3rcjibl8kkg4 v10; gm_t08olq97rscn3 v11; uint32_t v12; gm_tcc1rq4n1avb2 v13; gm_t3877pk7lv748 v14; void * v15; gm_tbl8il92l97ut v16; gm_tlcl4u558l6p5 v17; gm_tao63pk3r18v5 v18; void * v19; void * v20; void * v21; void * v22; uint32_t v23; uint32_t v24; uint32_t v25; gm_t8ghgl2jj0qha v26; gm_trl9d7m1k5lbd v27; gm_ta612fil812pm v28; gm_t8jsc4n9vp2ib v29; gm_t9q8lhljes74c v30; gm_to76jli3bqddq v31; gm_b16_8 v32; gm_b16_8 v33; void * v34; gm_ttggq7ng4kp3p v35; void * v36; gm_tsplfr33dsvji v37; gm_t3dcoc7077t1q v38; gm_t083kd7b1kkag v39; gm_tlcl4u558l6p5 v40; gm_tkaapcii86udk v41; gm_tlcl4u558l6p5 v42; void * v43; gm_trl2khmuphncd v44; gm_t710lsrq1m8gk v45; gm_teo9d4mncjfdu v46; gm_te9hrk0u35rev v47; gm_ttggq7ng4kp3p v48; void * v49; gm_t3mf58gv9kf3n v50; void * v51; void * v52; void * v53; void * v54; gm_tandvbt63uk7n v55; gm_t710lsrq1m8gk v56; } f1; } gm_tmun1frmr8p8u;
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
_Static_assert(sizeof(gm_t5si4verbkncp) == 96 && _Alignof(gm_t5si4verbkncp) == 8 && offsetof(gm_t5si4verbkncp, f0) == 0 && offsetof(gm_t5si4verbkncp, f1) == 8 && offsetof(gm_t5si4verbkncp, f2) == 80, "layout of `Expr`");
_Static_assert(sizeof(gm_ta6d02vm4prht) == 112 && _Alignof(gm_ta6d02vm4prht) == 8 && offsetof(gm_ta6d02vm4prht, f0) == 0 && offsetof(gm_ta6d02vm4prht, f1) == 8, "layout of `LocalBinding`");
typedef struct { uint64_t f0; gm_t5si4verbkncp f1; } gm_ta74l48cll4ro;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tmun1frmr8p8u f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_th7vjdre624ls;
typedef struct { gm_t5si4verbkncp f0; uint8_t f1; uint8_t pe[7]; } gm_ti19qe78ki36r;
typedef struct { gm_t08olq97rscn3 f0; gm_t5si4verbkncp f1; } gm_tjtk8h3nu7tan;
_Static_assert(sizeof(gm_tmun1frmr8p8u) == 64 && _Alignof(gm_tmun1frmr8p8u) == 8 && offsetof(gm_tmun1frmr8p8u, f0) == 0 && offsetof(gm_tmun1frmr8p8u, f1) == 8, "layout of `ExprKind`");
typedef struct { uint64_t f0; gm_t5si4verbkncp f1; uint8_t f2; uint8_t pe[7]; } gm_tnb7d1ku7ghtb;
typedef struct { gm_ta6d02vm4prht f0; uint8_t f1; uint8_t pe[7]; } gm_trf21hcupcc4r;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t5si4verbkncp v0; gm_tjtk8h3nu7tan v1; gm_t5si4verbkncp v2; } f1; } gm_t7gks08e82ne4;
_Static_assert(sizeof(gm_ta74l48cll4ro) == 104 && _Alignof(gm_ta74l48cll4ro) == 8 && offsetof(gm_ta74l48cll4ro, f0) == 0 && offsetof(gm_ta74l48cll4ro, f1) == 8, "layout of `(usize, Expr)`");
_Static_assert(sizeof(gm_th7vjdre624ls) == 88 && _Alignof(gm_th7vjdre624ls) == 8 && offsetof(gm_th7vjdre624ls, f0) == 0 && offsetof(gm_th7vjdre624ls, f1) == 8 && offsetof(gm_th7vjdre624ls, f2) == 72, "layout of `Expr`");
_Static_assert(sizeof(gm_ti19qe78ki36r) == 104 && _Alignof(gm_ti19qe78ki36r) == 8 && offsetof(gm_ti19qe78ki36r, f0) == 0 && offsetof(gm_ti19qe78ki36r, f1) == 96, "layout of `?Expr`");
_Static_assert(sizeof(gm_tjtk8h3nu7tan) == 128 && _Alignof(gm_tjtk8h3nu7tan) == 8 && offsetof(gm_tjtk8h3nu7tan, f0) == 0 && offsetof(gm_tjtk8h3nu7tan, f1) == 32, "layout of `(name: Ident, value: Expr)`");
_Static_assert(sizeof(gm_tnb7d1ku7ghtb) == 112 && _Alignof(gm_tnb7d1ku7ghtb) == 8 && offsetof(gm_tnb7d1ku7ghtb, f0) == 0 && offsetof(gm_tnb7d1ku7ghtb, f1) == 8 && offsetof(gm_tnb7d1ku7ghtb, f2) == 104, "layout of `ArgSource`");
_Static_assert(sizeof(gm_trf21hcupcc4r) == 120 && _Alignof(gm_trf21hcupcc4r) == 8 && offsetof(gm_trf21hcupcc4r, f0) == 0 && offsetof(gm_trf21hcupcc4r, f1) == 112, "layout of `?LocalBinding`");
_Static_assert(sizeof(gm_t7gks08e82ne4) == 136 && _Alignof(gm_t7gks08e82ne4) == 8 && offsetof(gm_t7gks08e82ne4, f0) == 0 && offsetof(gm_t7gks08e82ne4, f1) == 8, "layout of `ArgKind`");
typedef struct { gm_t7gks08e82ne4 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tghiimnea794m;
_Static_assert(sizeof(gm_tghiimnea794m) == 152 && _Alignof(gm_tghiimnea794m) == 8 && offsetof(gm_tghiimnea794m, f0) == 0 && offsetof(gm_tghiimnea794m, f1) == 136, "layout of `Arg`");
struct gm_fr_add_fix_edits_em0b48a {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* l */
    gm_b0_1 ret;
};
struct gm_fr_add_note_46v502s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_bind_available_effects_uav06po {
    gm_frame h;
    gm_toa2vhe3l4hfr l13; /* x */
    gm_b0_1 ret;
};
struct gm_fr_bind_literal_fallbacks_r2021qp {
    gm_frame h;
    void * l0; /* cx */
    void * l1; /* sig */
    void * l2; /* binds */
    uint8_t l11; /* mentions */
    gm_trqfvmjtt4sij l13; /* found */
    gm_b0_1 ret;
};
struct gm_fr_bind_unit_defaults_htn8poj {
    gm_frame h;
    gm_t5v0c8ia6a5mo l8; /* p */
    gm_b0_1 ret;
};
struct gm_fr_block_typed_e7svg7n {
    gm_frame h;
    void * ret;
};
struct gm_fr_check_generic_constraint_6138rrh {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_clearly_value_f7icrt5 {
    gm_frame h;
    gm_ta6d02vm4prht l3; /* b */
    uint8_t ret;
};
struct gm_fr_coerce_generic_args_9ald24q {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* out */
    gm_trqfvmjtt4sij l6; /* slot */
    gm_t5v0c8ia6a5mo l10; /* p */
    gm_td7pkamr64l0c ret;
};
struct gm_fr_comptime_arg_vtq6sop {
    gm_frame h;
    gm_ta6d02vm4prht l4; /* b */
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_denotes_type_jgfet92 {
    gm_frame h;
    gm_tet9guhev5r4u l4; /* i */
    uint8_t ret;
};
struct gm_fr_effect_args_name_jgklot1 {
    gm_frame h;
    void * l0; /* s */
    uint32_t l2; /* pid */
    uint8_t l3; /* found */
    gm_toa2vhe3l4hfr l6; /* a */
    uint8_t ret;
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
struct gm_fr_empty_slice_3l1ts9q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_4l4svrs {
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
struct gm_fr_empty_slice_8fnsr5h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8q3kspo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_92arfe8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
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
struct gm_fr_empty_slice_g3tddrb_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s1lbe5s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s801pu6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_v5cv86p {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vj3ckdj_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_eq_60fjn21 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    uint8_t ret;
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
struct gm_fr_extend_nkql463_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_file_o15fqku {
    gm_frame h;
    void * ret;
};
struct gm_fr_first_runtime_param_235q6pp {
    gm_frame h;
    gm_t5v0c8ia6a5mo l5; /* p */
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_fn_8roqsm7 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fn_9a1fl4j {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_dbvceo9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_gnv5vqe {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_k2nqlk3 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fn_maujclc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_s5mp4ph {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_tvi1aj4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_3ifsvek {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_41hm2he {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_5k1v0hr {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_7u7i1da {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_8tl219j {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9n2qn66 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_d2d7bae {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_dvcvfgj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_gnka841 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_itam0lj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_kj30rlk {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_ldnd7h1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_m4otrtu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_obibpjh {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_qk20moi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_qv493su {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_r57fu0b {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_s1gurul {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_vns89mr {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_generic_call_2tlofdi {
    gm_frame h;
    gm_tl3kk5hlfr2df l5; /* sig */
    gm_t5v0c8ia6a5mo l11; /* p */
    gm_trqfvmjtt4sij l12; /* named */
    gm_tghiimnea794m l15; /* a */
    gm_trqfvmjtt4sij l17; /* slot */
    gm_t5v0c8ia6a5mo l21; /* p */
    gm_ts5t31j0bugq1 l22; /* packed */
    gm_tghiimnea794m l28; /* a */
    gm_trqfvmjtt4sij l29; /* stmts */
    void * ret;
};
struct gm_fr_generic_call_packed_h7ssi9n {
    gm_frame h;
    void * l0; /* cx */
    gm_tl3kk5hlfr2df l6; /* sig */
    gm_trqfvmjtt4sij l8; /* named */
    gm_trqfvmjtt4sij l9; /* positional */
    gm_tghiimnea794m l12; /* a */
    gm_t5si4verbkncp l14; /* e */
    gm_trqfvmjtt4sij l16; /* targets */
    gm_t5v0c8ia6a5mo l20; /* p */
    gm_t5v0c8ia6a5mo l25; /* p */
    gm_trqfvmjtt4sij l26; /* binds */
    gm_trqfvmjtt4sij l27; /* literal_args */
    gm_trqfvmjtt4sij l29; /* values */
    gm_trqfvmjtt4sij l32; /* sources */
    gm_t5si4verbkncp l36; /* e */
    gm_tghiimnea794m l39; /* a */
    gm_t5si4verbkncp l41; /* e */
    gm_trqfvmjtt4sij l43; /* source_order */
    gm_tnb7d1ku7ghtb l46; /* src */
    gm_trqfvmjtt4sij l47; /* iter_pre */
    gm_trqfvmjtt4sij l55; /* fixed */
    gm_t5v0c8ia6a5mo l64; /* p */
    uint8_t l69; /* unbound */
    gm_t5v0c8ia6a5mo l73; /* q */
    gm_ti19qe78ki36r l74; /* lit */
    gm_t5si4verbkncp l75; /* l */
    gm_t5si4verbkncp l76; /* arg */
    uint8_t l79; /* mentions_free */
    gm_trqfvmjtt4sij l81; /* found */
    gm_trqfvmjtt4sij l87; /* map */
    gm_trqfvmjtt4sij l92; /* written */
    gm_tnb7d1ku7ghtb l96; /* src */
    gm_td7pkamr64l0c l97; /* coerced */
    gm_trqfvmjtt4sij l99; /* slot */
    void * ret;
};
struct gm_fr_generic_fn_from_expected_ok2k7go {
    gm_frame h;
    gm_tddtjfggdat0d l5; /* want */
    gm_tl3kk5hlfr2df l6; /* sig */
    gm_trqfvmjtt4sij l7; /* runtime */
    gm_t5v0c8ia6a5mo l10; /* p */
    gm_trqfvmjtt4sij l11; /* binds */
    gm_trqfvmjtt4sij l16; /* targs */
    void * ret;
};
struct gm_fr_generic_type_args_mj9hh1l {
    gm_frame h;
    gm_trqfvmjtt4sij l11; /* targs */
    gm_t5v0c8ia6a5mo l19; /* p */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_given_by_name_pd5ma4t {
    gm_frame h;
    gm_tghiimnea794m l3; /* a */
    uint8_t ret;
};
struct gm_fr_has_infer_3o82a0b {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_has_param_u9t0efs {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_inferable_param_f80lrdi {
    gm_frame h;
    void * l0; /* s */
    uint32_t l3; /* pid */
    gm_t5v0c8ia6a5mo l10; /* q */
    uint32_t l11; /* all */
    uint32_t l12; /* computed */
    uint8_t ret;
};
struct gm_fr_int_ci6airg {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_instantiation_vgsqc8f {
    gm_frame h;
    gm_b16_8 l2; /* args */
    gm_t5v0c8ia6a5mo l8; /* p */
    gm_trqfvmjtt4sij l9; /* targets */
    gm_t5v0c8ia6a5mo l13; /* p */
    gm_t5v0c8ia6a5mo l20; /* p */
    gm_t5si4verbkncp l24; /* e */
    gm_t5v0c8ia6a5mo l25; /* p */
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_t53at80pfdus3 ret;
};
struct gm_fr_list_5dhgg4i {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_89e90o6 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_ir0h3tc_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_jekodor {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_lnmdod1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_nof7vfj {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_oalq03d {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_p2dh8s2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_pmp06kq {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_s83jn2q {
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
struct gm_fr_location_function_thau9ff {
    gm_frame h;
    gm_b16_8 ret;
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
struct gm_fr_no_inference_from_fn_klvrs5n {
    gm_frame h;
    gm_t4gut2c9fj1kt l3; /* d */
    gm_t4gut2c9fj1kt l5; /* d */
    gm_th7vjdre624ls l9; /* el */
    gm_b0_1 ret;
};
struct gm_fr_normalize_value_fgo7ofj {
    gm_frame h;
    gm_tbci5ospk5nnn l10; /* i */
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_order_generic_args_m8gcs0c {
    gm_frame h;
    gm_b16_8 l5; /* source_order */
    gm_trqfvmjtt4sij l6; /* pre */
    gm_b16_8 ret;
};
struct gm_fr_param_constraints_2k5fnnl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_param_default_h93ci1m {
    gm_frame h;
    void * ret;
};
struct gm_fr_param_kind_a0aikmb {
    gm_frame h;
    gm_tnnjeerolos0a ret;
};
struct gm_fr_param_name_rbnop5l {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_0ee93e4 {
    gm_frame h;
    gm_tnb7d1ku7ghtb l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_0o3323p {
    gm_frame h;
    gm_tl7hpf5nlilqq l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_14olj4s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_cl1fihl {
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
struct gm_fr_push_h69n5fi {
    gm_frame h;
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
struct gm_fr_push_r2k6rjf {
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
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_1sqb3ir {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_51kssak {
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
struct gm_fr_regrow_61fb705_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_dv63scj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h08har5_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hkmvuvc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j4iu2lk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j7fb9h1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_k4j2gj3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_q44geqn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_urfcki5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_cannot_infer_tor1q4u {
    gm_frame h;
    gm_t5v0c8ia6a5mo l11; /* p */
    gm_t5v0c8ia6a5mo l17; /* p */
    gm_t4gut2c9fj1kt l20; /* d */
    gm_t0vh9i8m50f41 l21; /* <temporary array> */
    gm_t5v0c8ia6a5mo l27; /* q */
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_same_int_value_ngrqsok {
    gm_frame h;
    gm_tbci5ospk5nnn l5; /* i */
    gm_tbci5ospk5nnn l6; /* j */
    uint8_t ret;
};
struct gm_fr_set_bind_nsjnlvq {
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
struct gm_fr_show_int_ub6npub {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* v */
    gm_b16_8 ret;
};
struct gm_fr_show_kmjeh8s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_slice_5dt9121 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_source_location_nc1oola {
    gm_frame h;
    gm_trqfvmjtt4sij l7; /* fields */
    void * ret;
};
struct gm_fr_source_position_taggjb0 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_span_text_sv6qv18 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_stable_sort_by_3nevrtc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_stable_sort_by_spa1mja {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_string_ty_j74ff0o {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_to_decimal_8bshn5b {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_too_many_generic_args_bs99n7s {
    gm_frame h;
    gm_t5v0c8ia6a5mo l13; /* p */
    gm_b0_1 ret;
};
struct gm_fr_u8_ty_afkvj25 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_usize_ty_qnrd30f {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_walk_v858co7 {
    gm_frame h;
    void * l0; /* s */
    gm_closure l2; /* f */
    gm_t53at80pfdus3 l3; /* k */
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq6groq37ram(const uint8_t *a, const uint8_t *b);
inline bool gm_eq7mri15hk78(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eqkricceou4u(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_edits_em0b48a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_arg_value_gavegdu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_array_as_slice_gvflfg2(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_available_7okjiog(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_bind_available_effects_uav06po(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_bind_literal_fallbacks_r2021qp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) void * gm_f_bind_temp_sa5rcbr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_bind_unit_defaults_htn8poj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, void * a3);
__attribute__((aligned(4))) uint64_t gm_f_bits_lr3of4i(const void * a0);
inline __attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_bound_to_5c11t0h(gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_check_generic_constraint_6138rrh(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) uint8_t gm_f_clearly_value_f7icrt5(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_coerce_generic_args_9ald24q(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_comptime_arg_vtq6sop(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_comptime_value_l5orc93(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2, void * a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_constraint_name_ombut3o(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) void * gm_f_default_value_lo723gi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) uint8_t gm_f_denotes_type_jgfet92(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_effect_args_name_jgklot1(void * a0, void * a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_empty_effects_r0iv3pv(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3l1ts9q(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_4l4svrs(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8fnsr5h(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8q3kspo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_92arfe8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dgpnm3t(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s801pu6(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_v5cv86p(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void);
inline __attribute__((aligned(4))) uint8_t gm_f_eq_60fjn21(const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_1eek7pr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_nkql463_2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1);
__attribute__((aligned(4))) void * gm_f_finish_call_kjknkfg(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2, uint8_t a3);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_first_runtime_param_235q6pp(void * a0, uint8_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_fn_8roqsm7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_9a1fl4j(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_dbvceo9(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_gnv5vqe(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) uint8_t gm_f_fn_k2nqlk3(void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_maujclc(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) void gm_f_fn_name_at_5o2j1h9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) void * gm_f_fn_ref_aqs2fl4(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_s5mp4ph(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_tvi1aj4(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) void gm_f_for_each_component_o5cuh7c(void * a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3ifsvek(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_41hm2he(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5k1v0hr(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7u7i1da(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8tl219j(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9n2qn66(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d2d7bae(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dvcvfgj(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gnka841(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_h5s5tmr(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_itam0lj(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kj30rlk(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ldnd7h1(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_m4otrtu(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n3u30k9(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_obibpjh(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qk20moi(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qv493su(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r57fu0b(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rkil4k4(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s1gurul(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vns89mr(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void * gm_f_generic_call_2tlofdi(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_generic_call_packed_h7ssi9n(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, gm_tf5srh4mp4b3i a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void * gm_f_generic_fn_from_expected_ok2k7go(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_generic_type_args_mj9hh1l(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) uint8_t gm_f_given_by_name_pd5ma4t(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_has_infer_3o82a0b(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_has_param_u9t0efs(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_inferable_param_f80lrdi(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_instantiate_35r5pb2(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
__attribute__((aligned(4))) uint8_t gm_f_int_fits_imbqv0c(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_int_key_dmcraup(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_const_ref_arg_s0f37he(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_instantiation_vgsqc8f(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_site_8sr7vam(void * a0);
__attribute__((aligned(4))) void gm_f_iterator_arg_r0if28f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint8_t gm_f_iterator_call_as_value_00i5mch(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void gm_f_key_int_pqscuvn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_cs9ufftihtbpo2 gm_f_line_col_9vn24mu(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_89e90o6(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jekodor(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_lnmdod1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_oalq03d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_p2dh8s2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_pmp06kq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_location_function_thau9ff(void * a0);
__attribute__((aligned(4))) uint8_t gm_f_looks_like_type_ho5qv1k(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_lookup_local_6f38t7p(void *gm_out, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) int32_t gm_f_mag_cmp_s39veq6(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_match_params_6vndkud(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, void * a3);
inline __attribute__((aligned(4))) uint8_t gm_f_mentions_error_37knu7r(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_merge_sort_3cnr3mo(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_merge_sort_fp6fkii(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_new_dsbahke(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_no_inference_from_fn_klvrs5n(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_normalize_value_fgo7ofj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_not_first_class_dve75oi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_order_generic_args_m8gcs0c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_b16_8 a3, void * a4, gm_b16_8 a5);
__attribute__((aligned(4))) void gm_f_pack_rest_args_cknfrfl(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_param_constraints_2k5fnnl(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void * gm_f_param_default_h93ci1m(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, void * a3, gm_t88rcucg1b7uk a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_param_index_78k4iut(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_tnnjeerolos0a gm_f_param_kind_a0aikmb(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_param_name_rbnop5l(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0ee93e4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_14olj4s(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_cl1fihl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_h69n5fi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tplpbqf3duvn3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_r2k6rjf(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_record_effects_0eel5vu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1sqb3ir(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_51kssak(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_dv63scj(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j7fb9h1(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_q44geqn(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_remove_iqb0btt(void *gm_out, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_report_cannot_infer_tor1q4u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_effect_arg_4h6q4qv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_ty_uk6c1lp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_same_int_value_ngrqsok(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint8_t gm_f_satisfies_p0n2er8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_second_class_part_k6i54mk(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_bind_nsjnlvq(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_settle_h9ikvs5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_int_ub6npub(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_source_location_nc1oola(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_source_location_ty_slllard(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint64_t gm_f_source_position_taggjb0(gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_span_text_sv6qv18(void * a0, gm_cseahvg8v7p0vs a1);
__attribute__((aligned(4))) void gm_f_spread_generic_args_8qtof2f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2);
inline __attribute__((aligned(4))) void gm_f_stable_sort_by_3nevrtc(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) void gm_f_stable_sort_by_spa1mja(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_subst_a2s1mb3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_subst_effects_jnlbu5m(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_too_many_generic_args_bs99n7s(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_b16_8 a3, gm_b16_8 a4, uint64_t a5, gm_tl874t2atnlh3 a6);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_type_of_name_oqtujpn(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_type_param_3av4r8i(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_using_slice_792h6nm(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_walk_v858co7(void * a0, gm_csguankko4lmhd a1, gm_closure a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
extern uint8_t gm_k2hvdevglqo[40] __attribute__((aligned(8)));
extern uint8_t gm_kl1u6nba7uk[40] __attribute__((aligned(8)));
extern uint8_t gm_kn1k0rc59ml[40] __attribute__((aligned(8)));
extern uint8_t gm_kqo3mlkd8q1[40] __attribute__((aligned(8)));
extern const uint8_t gm_s14lpmr3v2vk3[57];
extern const uint8_t gm_s18lfp59o2lag[57];
extern const uint8_t gm_s1cbu3jc19u4t[36];
extern const uint8_t gm_s1f440st4mnkp[2];
extern const uint8_t gm_s26emr7fhbmjr[22];
extern const uint8_t gm_s27tmg3h56aru[53];
extern const uint8_t gm_s2pmug7pm7rdg[31];
extern const uint8_t gm_s6kdis17b15fm[114];
extern const uint8_t gm_s8pjuqfuormq3[51];
extern const uint8_t gm_s9h42skj8t388[90];
extern const uint8_t gm_sag54uem03dhc[17];
extern const uint8_t gm_savtbnmf9bjnr[17];
extern const uint8_t gm_sb7685j14iksa[41];
extern const uint8_t gm_sb7jq1p8shp96[113];
extern const uint8_t gm_sett0rbmg4jjf[60];
extern const uint8_t gm_sf7ldnukv79cp[24];
extern const uint8_t gm_sg47f6qrh6jrs[32];
extern const uint8_t gm_sg58j44mq0qb5[61];
extern const uint8_t gm_sg7ronlh5k7js[84];
extern const uint8_t gm_sgj7bt7nru3s1[27];
extern const uint8_t gm_sjjcm6bafumir[47];
extern const uint8_t gm_slbgk65sat4bm[8];
extern const uint8_t gm_smq842qg8d7u6[119];
extern const uint8_t gm_so1us53sh0cre[44];
extern const uint8_t gm_soim4k70n6bc7[3];
extern const uint8_t gm_sonq8sf0vvvvr[127];
extern const uint8_t gm_spgfbquq93iqp[43];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srckg5f2c0p31ur[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcrorgjlg51brd[];
extern const char gm_srcv1nri2247d2r[];
extern const uint8_t gm_srqr27qbutlf7[78];
extern const uint8_t gm_srv4cua6q51nq[5];
extern const uint8_t gm_sseb1k7dlt7ge[67];
extern const uint8_t gm_stl5olh2jfr0d[40];
extern const gm_tmpl gm_tpl06vq09a1bq44;
extern const gm_tmpl gm_tpl0e4rd6ag9tqa;
extern const gm_tmpl gm_tpl0n7kmejjk8it;
extern const gm_tmpl gm_tpl0rlavm9oqi24;
extern const gm_tmpl gm_tpl1o8uodh0pvjc;
extern const gm_tmpl gm_tpl5g0hj2vn6uah;
extern const gm_tmpl gm_tpl7q5nkhpklqbs;
extern const gm_tmpl gm_tpl7r51aeh92b80;
extern const gm_tmpl gm_tpl82nt5tav1er7;
extern const gm_tmpl gm_tplablvqji1bpu7;
extern const gm_tmpl gm_tplbn5t5stpvru2;
extern const gm_tmpl gm_tplfdsuiujvavc8;
extern const gm_tmpl gm_tplhonv8g349dv9;
extern const gm_tmpl gm_tplidajav2hoc6k;
extern const gm_tmpl gm_tplj0t0s73b2v4j;
extern const gm_tmpl gm_tpllir4kiseuk2b;
extern const gm_tmpl gm_tplnevoink17fov;
extern const gm_tmpl gm_tplrq1qj3euarkk;
extern const gm_tmpl gm_tplvle6f1rmlmjh;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq6groq37ram(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint64_t, a) == GM_LD(uint64_t, b);
}
inline bool gm_eq7mri15hk78(const uint8_t *a, const uint8_t *b) {
    if (a[8] != b[8]) return false;
    return !a[8] || gm_eq6groq37ram(a, b);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eqkricceou4u(const uint8_t *a, const uint8_t *b) {
    if (a[4] != b[4]) return false;
    return !a[4] || gm_eq467d5cm1d5(a, b);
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
inline __attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_block_typed_e7svg7n F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_b16_8 gm_l1; /* stmts */
    void * gm_l2; /* tail */
    gm_tl874t2atnlh3 gm_l3; /* span */
    GM_STACK_CHECK(&F, 228u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    void * t4 = gm_l2;
    gm_tl874t2atnlh3 t5 = gm_l3;
    gm_tgabaikr08mjg t6;
    GM_ST(uint32_t, (uint8_t *)&t6 + 36, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t3);
    GM_ST(void *, ((uint8_t *)&t6 + 16), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 24), t5);
    void * t7 = gm_f_new_dsbahke((void *)NULL, cx, NULL, &t6, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kn1k0rc59ml)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tl874t2atnlh3 t8 = gm_l3;
    gm_tmun1frmr8p8u t9;
    memset(&t9, 0, sizeof t9);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)45ULL));
    GM_ST(void *, ((uint8_t *)&t9 + 8), t7);
    void * t10 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t2, &t9, t8);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3l1ts9q(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3l1ts9q F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 112)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_4l4svrs(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_4l4svrs F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8fnsr5h(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8fnsr5h F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8q3kspo(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8q3kspo F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_v5cv86p(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_v5cv86p F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_vj3ckdj_2 F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_nkql463_2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_nkql463_2 F;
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
        gm_b0_1 t15 = gm_f_regrow_h08har5_2((void *)NULL, cx, NULL, t12, t13, t14);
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
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srcv1nri2247d2r, 82, 75);
    void * t6 = (void *)(((uint8_t *)t3) + (uintptr_t)t5 * 80);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_fn_8roqsm7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_fn_8roqsm7 F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 99u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_order_generic_args_m8gcs0c *)((&F.h)->up))->l5));
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)t3));
    uint64_t t5 = gm_f_source_position_taggjb0(t2, t4);
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_order_generic_args_m8gcs0c *)((&F.h)->up))->l5));
    void * t7 = gm_l1;
    uint64_t t8 = GM_LD(uint64_t, ((uint8_t *)t7));
    uint64_t t9 = gm_f_source_position_taggjb0(t6, t8);
    uint8_t t10 = (t5 < t9);
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_9a1fl4j(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_fn_9a1fl4j F;
    gm_t88rcucg1b7uk gm_l0; /* c */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_walk_v858co7 *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t3 = gm_l0;
    gm_closure t4 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_walk_v858co7 *)((&F.h)->up))->l2));
    gm_f_walk_v858co7(t2, GM_CONV(gm_csguankko4lmhd, t3), t4);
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
inline __attribute__((aligned(4))) uint8_t gm_f_fn_k2nqlk3(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_k2nqlk3 F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 37u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 104));
    void * t4 = gm_l1;
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)t4) + 104));
    uint8_t t6 = (t3 < t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_tvi1aj4(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_fn_tvi1aj4 F;
    gm_t88rcucg1b7uk gm_l0; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 147u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_effect_args_name_jgklot1 *)((&F.h)->up))->l0));
        void * t3 = (void *)(((uint8_t *)t2) + 8);
        gm_t88rcucg1b7uk t4 = gm_l0;
        gm_t53at80pfdus3 t5;
        gm_f_kind_jcnt4hm((void *)&t5, t3, GM_CONV(gm_csguankko4lmhd, t4));
        uint32_t t6 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_effect_args_name_jgklot1 *)((&F.h)->up))->l2));
        uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t5) + 0));
        uint8_t t8 = (uint8_t)(t7 == ((uint8_t)19ULL));
        if (t8) {
            uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&t5) + 8));
            t8 = (uint8_t)(t9 == t6);
        }
        uint8_t t10 = (uint8_t)(t8);
        gm_t53at80pfdus3 t11;
        memset(&t11, 0, sizeof t11);
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)19ULL));
        GM_ST(uint32_t, ((uint8_t *)&t11 + 8), t6);
        if (t10) {
            GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_effect_args_name_jgklot1 *)((&F.h)->up))->l3), ((uint8_t)1));
        }
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3ifsvek(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_3ifsvek F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sg58j44mq0qb5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(60));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplablvqji1bpu7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_41hm2he(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_41hm2he F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s9h42skj8t388));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(89));
    gm_b16_8 t3 = gm_f_format_h5s5tmr((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplfdsuiujvavc8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5k1v0hr(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_5k1v0hr F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_savtbnmf9bjnr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvle6f1rmlmjh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7u7i1da(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7u7i1da F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sett0rbmg4jjf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(59));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplidajav2hoc6k), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8tl219j(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_8tl219j F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_srqr27qbutlf7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(77));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl82nt5tav1er7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9n2qn66(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9n2qn66 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg47f6qrh6jrs));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(31));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl5g0hj2vn6uah), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d2d7bae(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_d2d7bae F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s14lpmr3v2vk3));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(56));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl0rlavm9oqi24), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dvcvfgj(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_dvcvfgj F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_so1us53sh0cre));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(43));
    gm_b16_8 t3 = gm_f_format_rkil4k4((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tplnevoink17fov), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gnka841(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_gnka841 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s18lfp59o2lag));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(56));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl7q5nkhpklqbs), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_itam0lj(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_itam0lj F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sb7685j14iksa));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(40));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhonv8g349dv9), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kj30rlk(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_kj30rlk F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjjcm6bafumir));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(46));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpl06vq09a1bq44), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ldnd7h1(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ldnd7h1 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sb7jq1p8shp96));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(112));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplj0t0s73b2v4j), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_m4otrtu(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_m4otrtu F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smq842qg8d7u6));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(118));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl0n7kmejjk8it), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_obibpjh(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_obibpjh F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spgfbquq93iqp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(42));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpllir4kiseuk2b), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qk20moi(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_qk20moi F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1cbu3jc19u4t));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(35));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbn5t5stpvru2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qv493su(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_qv493su F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s27tmg3h56aru));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(52));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplrq1qj3euarkk), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r57fu0b(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_r57fu0b F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2pmug7pm7rdg));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(30));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl7r51aeh92b80), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s1gurul(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_s1gurul F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sonq8sf0vvvvr));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(126));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl0e4rd6ag9tqa), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vns89mr(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_vns89mr F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sf7ldnukv79cp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(23));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl1o8uodh0pvjc), t2);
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_param_u9t0efs(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_param_u9t0efs F;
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
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 249, 57);
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t3) + (uintptr_t)t5 * 1));
    uint8_t t7 = (uint8_t)(t6 & ((uint8_t)1ULL));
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
inline __attribute__((aligned(4))) void gm_f_list_89e90o6(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_89e90o6 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_4l4svrs();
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
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ir0h3tc_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vj3ckdj_2();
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
inline __attribute__((aligned(4))) void gm_f_list_lnmdod1(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_lnmdod1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3l1ts9q();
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
inline __attribute__((aligned(4))) void gm_f_list_oalq03d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_oalq03d F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8fnsr5h();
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
inline __attribute__((aligned(4))) void gm_f_list_p2dh8s2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_p2dh8s2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_v5cv86p();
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
inline __attribute__((aligned(4))) void gm_f_list_pmp06kq(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_pmp06kq F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8q3kspo();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_param_constraints_2k5fnnl(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_param_constraints_2k5fnnl F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 1168));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 1168) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srckg5f2c0p31ur, 252, 78);
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((((uint8_t *)t3) + (uintptr_t)t5 * 48) + 8));
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_param_default_h93ci1m(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, void * a3, gm_t88rcucg1b7uk a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_param_default_h93ci1m F;
    void * gm_l0; /* cx */
    void * gm_l1; /* p */
    uint64_t gm_l2; /* module */
    void * gm_l3; /* d */
    gm_t88rcucg1b7uk gm_l4; /* ty */
    gm_tl874t2atnlh3 gm_l5; /* span */
    GM_STACK_CHECK(&F, 138u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    void * t2 = gm_l1;
    uint8_t t3 = gm_f_is_site_8sr7vam(t2);
    uint8_t t4 = (uint8_t)!t3;
    if (t4) {
        void * t5 = gm_l0;
        uint64_t t6 = gm_l2;
        void * t7 = gm_l3;
        gm_t88rcucg1b7uk t8 = gm_l4;
        void * t9 = gm_f_default_value_lo723gi((void *)NULL, cx, NULL, t5, t6, t7, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t9;
        goto gm_fret;
    }
    void * t10 = gm_l0;
    gm_tl874t2atnlh3 t11 = gm_l5;
    void * t12 = gm_f_source_location_nc1oola((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_tnnjeerolos0a gm_f_param_kind_a0aikmb(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_param_kind_a0aikmb F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 1168));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 1168) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srckg5f2c0p31ur, 249, 62);
    gm_tnnjeerolos0a t6 = GM_LD(gm_tnnjeerolos0a, (((uint8_t *)t3) + (uintptr_t)t5 * 48));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_param_name_rbnop5l(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_param_name_rbnop5l F;
    void * gm_l0; /* t */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 256));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 256) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 290, 61);
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t3) + (uintptr_t)t5 * 16));
    F.ret = t6;
    goto gm_fret;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0ee93e4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0ee93e4 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_3l1ts9q();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_q44geqn((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 112), ((uint8_t *)a1), 112);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 112)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_14olj4s(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_14olj4s F;
    void * gm_l0; /* l */
    gm_tf1bjg81u0glv gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_v5cv86p();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_51kssak((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_cl1fihl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_cl1fihl F;
    void * gm_l0; /* l */
    gm_thsh8t5u55gps gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_4l4svrs();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_dv63scj((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 20), ((uint8_t *)a1), 20);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 20)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_h69n5fi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tplpbqf3duvn3 a1) {
    struct gm_fr_push_h69n5fi F;
    void * gm_l0; /* l */
    gm_tplpbqf3duvn3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_8fnsr5h();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_1sqb3ir((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tplpbqf3duvn3 t15 = gm_l1;
    GM_ST(gm_tplpbqf3duvn3, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_r2k6rjf(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_push_r2k6rjf F;
    void * gm_l0; /* l */
    void * gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_8q3kspo();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_j7fb9h1((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    void * t15 = gm_l1;
    GM_ST(void *, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
    uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)1ULL), &r20);
    uint64_t t22 = r20;
    uint64_t t23 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t24;
    GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 1)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1sqb3ir(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_1sqb3ir F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_51kssak(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_51kssak F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_dv63scj(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_dv63scj F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)20ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h08har5_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j7fb9h1(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_j7fb9h1 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_q44geqn(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_q44geqn F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)112ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_int_ub6npub(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_show_int_ub6npub F;
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        uint64_t t2 = gm_f_bits_lr3of4i(&(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l0)));
        uint8_t t3 = (t2 <= ((uint64_t)512ULL));
        if (t3) {
            gm_b16_8 t4 = gm_f_to_decimal_8bshn5b((void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l0)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
            F.ret = t5;
            goto gm_fret;
        }
    }
    {
        uint64_t t6 = gm_f_bits_lr3of4i(&(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l0)));
        gm_t4ce0jd3tdro4 t7;
        GM_ST(uint64_t, ((uint8_t *)&t7 + 0), t6);
        gm_b16_8 t8 = gm_f_format_5k1v0hr((void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
        F.ret = t9;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_span_text_sv6qv18(void * a0, gm_cseahvg8v7p0vs a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_span_text_sv6qv18 F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    GM_STACK_CHECK_SHALLOW(&F, 160u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint32_t t6 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    void * t7 = gm_f_file_o15fqku(t5, t6);
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 16));
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t7) + 16) + 8));
    uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    uint32_t t11 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t12 = (uintptr_t)t10;
    uint64_t t13 = (uintptr_t)t11;
    if (t12 > t13 || t13 > (uintptr_t)t9) gm_trap_slice(t12, t13, t9, gm_srcrorgjlg51brd, 735, 60);
    uint64_t t14 = ((uintptr_t)t11) - (uintptr_t)t10;
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(((uint8_t *)t8 + (uintptr_t)t10 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(t14));
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_stable_sort_by_3nevrtc(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_stable_sort_by_3nevrtc F;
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
    gm_f_merge_sort_3cnr3mo(t2, t3);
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
inline __attribute__((aligned(4))) void gm_f_stable_sort_by_spa1mja(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_stable_sort_by_spa1mja F;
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
    gm_f_merge_sort_fp6fkii(t2, t3);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_string_ty_j74ff0o F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = gm_f_u8_ty_afkvj25((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t5 = gm_f_slice_5dt9121((void *)NULL, cx, NULL, t2, ((uint8_t)1), t4);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_u8_ty_afkvj25 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 28u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t2, ((uint8_t)0), ((uint16_t)8ULL));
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
inline __attribute__((aligned(4))) void gm_f_walk_v858co7(void * a0, gm_csguankko4lmhd a1, gm_closure a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_walk_v858co7 F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 172u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    F.l2 = a2;
    gm_closure t2 = F.l2;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_closure t4 = t2;
    gm_node *ccx5 = t4.cx;
    void * t6 = t4.code;
    gm_b0_1 t7;
    if (GM_PTR_TAGGED(t6)) {
        ((void (*)(gm_csguankko4lmhd))GM_PTR_UNTAG(t6))(GM_CONV(gm_csguankko4lmhd, t3));
    } else {
        t7 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_t88rcucg1b7uk))t6)(t4.env, ccx5, NULL, t3);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = F.l0;
    void * t9 = (void *)(((uint8_t *)t8) + 8);
    gm_t88rcucg1b7uk t10 = gm_l1;
    gm_t53at80pfdus3 t11;
    gm_f_kind_jcnt4hm((void *)&t11, t9, GM_CONV(gm_csguankko4lmhd, t10));
    F.l3 = t11;
    void * t12 = (void *)((uint8_t *)&F.l3);
    gm_closure t13 = ((gm_closure){(void *)gm_f_fn_9a1fl4j, (void *)&F.h, cx});
    gm_f_for_each_component_o5cuh7c(t12, t13);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_bind_available_effects_uav06po(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_bind_available_effects_uav06po F;
    void * gm_l0; /* cx */
    void * gm_l1; /* sig */
    void * gm_l2; /* binds */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint32_t gm_l5; /* pid */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_tiilmfd16v3fc gm_l8; /* e */
    gm_b16_8 gm_l9; /* avail */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    gm_t88rcucg1b7uk gm_l14; /* xt */
    gm_t88rcucg1b7uk gm_l15; /* yt */
    GM_STACK_CHECK(&F, 786u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_tkn42u7na3t81 gm_l18;
    gm_tdr8bh2bm3fc8 gm_l19;
    void * t22 = gm_l1;
    gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)t22) + 80));
    gm_l3 = t23;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t24 = gm_l4;
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb1;
            }
            {
                void * t27 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t29 = gm_l4;
                {
                    {
                        uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)t27) + (uintptr_t)t29 * 4));
                        gm_l5 = t30;
                        void * t31 = gm_l2;
                        gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)t31));
                        gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
                        uint32_t t34 = gm_l5;
                        gm_tkn42u7na3t81 t35 = gm_f_bound_to_5c11t0h(t33, t34);
                        gm_l18 = t35;
                        {
                            {
                                uint8_t t36 = (uint8_t)((((uint8_t *)&gm_l18))[4] != 0);
                                if (t36) {
                                    goto gm_lb7;
                                }
                                gm_l17 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l17 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 339, 12);
                        }
gm_lb6:;
                        uint8_t t37 = gm_l17;
                        if (t37) {
                            gm_l16 = ((uint8_t)1);
                        } else {
                            void * t38 = gm_l0;
                            void * t39 = GM_LD(void *, (((uint8_t *)t38) + 384));
                            uint32_t t40 = gm_l5;
                            gm_tnnjeerolos0a t41 = gm_f_param_kind_a0aikmb(t39, t40);
                            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&t41) + 0));
                            uint8_t t43 = (uint8_t)(!(t42 == ((uint8_t)1ULL)));
                            gm_tnnjeerolos0a t44;
                            GM_ST(uint8_t, (uint8_t *)&t44 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t44 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t44 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)1ULL));
                            gm_l16 = t43;
                        }
                        uint8_t t45 = gm_l16;
                        if (t45) {
                            goto gm_lb3;
                        }
                        void * t46 = gm_l1;
                        gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)t46) + 64));
                        gm_l6 = t47;
                        gm_l7 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t48 = gm_l7;
                                uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                uint8_t t50 = (t48 < t49);
                                if (!t50) {
                                    goto gm_lb9;
                                }
                                {
                                    void * t51 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                    uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                    uint64_t t53 = gm_l7;
                                    {
                                        {
                                            memmove(((uint8_t *)&gm_l8), (((uint8_t *)t51) + (uintptr_t)t53 * 24), 24);
                                            void * t54 = gm_l0;
                                            void * t55 = GM_LD(void *, (((uint8_t *)t54) + 384));
                                            void * t56 = (void *)((uint8_t *)&gm_l8);
                                            uint32_t t57 = gm_l5;
                                            uint8_t t58 = gm_f_effect_args_name_jgklot1(t55, t56, t57);
                                            uint8_t t59 = (uint8_t)!t58;
                                            if (t59) {
                                                goto gm_lb11;
                                            }
                                            void * t60 = gm_l0;
                                            uint32_t t61 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                                            gm_b16_8 t62 = gm_f_available_7okjiog((void *)NULL, cx, NULL, t60, t61);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l9 = t62;
                                            uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                            uint8_t t64 = (!(t63 == ((uint64_t)1ULL)));
                                            if (t64) {
                                                goto gm_lb11;
                                            }
                                            gm_b16_8 t65 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
                                            gm_l10 = t65;
                                            gm_l11 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t66 = gm_l11;
                                                    uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                                    uint8_t t68 = (t66 < t67);
                                                    if (!t68) {
                                                        goto gm_lb14;
                                                    }
                                                    {
                                                        {
                                                            uint64_t t69 = gm_l11;
                                                            void * t70 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                                            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                                            uint64_t t72 = gm_l11;
                                                            gm_toa2vhe3l4hfr t73 = GM_LD(gm_toa2vhe3l4hfr, (((uint8_t *)t70) + (uintptr_t)t72 * 40));
                                                            GM_ST(uint64_t, ((uint8_t *)&gm_l19 + 0), t69);
                                                            GM_ST(gm_toa2vhe3l4hfr, ((uint8_t *)&gm_l19 + 8), t73);
                                                        }
                                                        {
                                                            {
                                                                uint64_t t74 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                                                                gm_l12 = t74;
                                                                memmove(((uint8_t *)&F.l13), (((uint8_t *)&gm_l19) + 8), 40);
                                                                {
                                                                    {
                                                                        uint64_t t75 = gm_l12;
                                                                        void * t76 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                                                        uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t77, gm_srcrorgjlg51brd, 345, 24);
                                                                        uint64_t t78 = GM_LD(uint64_t, (((((uint8_t *)t76) + (uintptr_t)((uint64_t)0ULL) * 24) + 8) + 8));
                                                                        uint8_t t79 = (t75 < t78);
                                                                        if (!t79) {
                                                                            goto gm_lb20;
                                                                        }
                                                                        uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 0));
                                                                        uint8_t t81 = (uint8_t)(t80 == ((uint8_t)0ULL));
                                                                        if (!t81) {
                                                                            goto gm_lb20;
                                                                        }
                                                                        gm_t88rcucg1b7uk t82 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l13) + 8));
                                                                        gm_l14 = t82;
                                                                        void * t83 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                                                        uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t84)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t84, gm_srcrorgjlg51brd, 345, 78);
                                                                        void * t85 = GM_LD(void *, ((((uint8_t *)t83) + (uintptr_t)((uint64_t)0ULL) * 24) + 8));
                                                                        uint64_t t86 = GM_LD(uint64_t, (((((uint8_t *)t83) + (uintptr_t)((uint64_t)0ULL) * 24) + 8) + 8));
                                                                        uint64_t t87 = gm_l12;
                                                                        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcrorgjlg51brd, 345, 78);
                                                                        uint8_t t88 = GM_LD(uint8_t, ((((uint8_t *)t85) + (uintptr_t)t87 * 40) + 0));
                                                                        uint8_t t89 = (uint8_t)(t88 == ((uint8_t)0ULL));
                                                                        if (!t89) {
                                                                            goto gm_lb20;
                                                                        }
                                                                        gm_t88rcucg1b7uk t90 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t85) + (uintptr_t)t87 * 40) + 8));
                                                                        gm_l15 = t90;
                                                                        void * t91 = gm_l0;
                                                                        void * t92 = GM_LD(void *, (((uint8_t *)t91) + 384));
                                                                        gm_t88rcucg1b7uk t93 = gm_l14;
                                                                        gm_t88rcucg1b7uk t94 = gm_l15;
                                                                        void * t95 = gm_l2;
                                                                        gm_b0_1 t96 = gm_f_match_params_6vndkud((void *)NULL, cx, NULL, t92, t93, t94, t95);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        goto gm_lb19;
                                                                    }
gm_lb20:;
                                                                }
gm_lb19:;
                                                                goto gm_lb17;
                                                            }
gm_lb18:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 344, 13);
                                                        }
gm_lb17:;
                                                    }
gm_lb16:;
                                                    uint64_t t97 = gm_l11;
                                                    uint64_t r98; bool o99 = __builtin_add_overflow(t97, ((uint64_t)1ULL), &r98);
                                                    uint64_t t100 = r98;
                                                    gm_l11 = t100;
                                                }
                                            }
gm_lb14:;
                                            goto gm_lb12;
                                        }
gm_lb13:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 340, 9);
                                    }
gm_lb12:;
                                }
gm_lb11:;
                                uint64_t t101 = gm_l7;
                                uint64_t r102; bool o103 = __builtin_add_overflow(t101, ((uint64_t)1ULL), &r102);
                                uint64_t t104 = r102;
                                gm_l7 = t104;
                            }
                        }
gm_lb9:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 338, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t105 = gm_l4;
            uint64_t r106; bool o107 = __builtin_add_overflow(t105, ((uint64_t)1ULL), &r106);
            uint64_t t108 = r106;
            gm_l4 = t108;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_bind_literal_fallbacks_r2021qp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3) {
    struct gm_fr_bind_literal_fallbacks_r2021qp F;
    gm_b16_8 gm_l3; /* literal_args */
    uint8_t gm_l4; /* any_free */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* g */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_thsh8t5u55gps gm_l10; /* la */
    gm_t88rcucg1b7uk gm_l12; /* t */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_tplpbqf3duvn3 gm_l16; /* b */
    GM_STACK_CHECK(&F, 693u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l17;
    gm_tkn42u7na3t81 gm_l18;
    uint8_t gm_l19;
    gm_tnnjeerolos0a gm_l20;
    uint8_t gm_l21;
    gm_tkn42u7na3t81 gm_l22;
    gm_l4 = ((uint8_t)0);
    void * t28 = F.l1;
    gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)t28) + 80));
    gm_l5 = t29;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t31 = gm_l6;
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t33 = (t31 < t32);
            if (!t33) {
                goto gm_lb1;
            }
            {
                void * t34 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t36 = gm_l6;
                {
                    {
                        uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)t34) + (uintptr_t)t36 * 4));
                        gm_l7 = t37;
                        {
                            {
                                void * t38 = F.l2;
                                gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)t38));
                                gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
                                uint32_t t41 = gm_l7;
                                gm_tkn42u7na3t81 t42 = gm_f_bound_to_5c11t0h(t40, t41);
                                gm_l18 = t42;
                                {
                                    {
                                        uint8_t t43 = (uint8_t)((((uint8_t *)&gm_l18))[4] != 0);
                                        if (t43) {
                                            goto gm_lb9;
                                        }
                                        gm_l17 = ((uint8_t)1);
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        gm_l17 = ((uint8_t)0);
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 303, 12);
                                }
gm_lb8:;
                                uint8_t t44 = gm_l17;
                                if (!t44) {
                                    goto gm_lb7;
                                }
                                void * t45 = F.l0;
                                void * t46 = GM_LD(void *, (((uint8_t *)t45) + 384));
                                uint32_t t47 = gm_l7;
                                gm_tnnjeerolos0a t48 = gm_f_param_kind_a0aikmb(t46, t47);
                                gm_l20 = t48;
                                {
                                    {
                                        uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
                                        uint8_t t50 = (uint8_t)(t49 == ((uint8_t)2ULL));
                                        if (!t50) {
                                            goto gm_lb12;
                                        }
                                        gm_l19 = ((uint8_t)0);
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                    {
                                        gm_l19 = ((uint8_t)1);
                                        goto gm_lb11;
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 303, 54);
                                }
gm_lb11:;
                                uint8_t t51 = gm_l19;
                                if (!t51) {
                                    goto gm_lb7;
                                }
                                gm_l4 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 302, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t52 = gm_l6;
            uint64_t r53; bool o54 = __builtin_add_overflow(t52, ((uint64_t)1ULL), &r53);
            uint64_t t55 = r53;
            gm_l6 = t55;
        }
    }
gm_lb1:;
    uint8_t t56 = gm_l4;
    if (t56) {
        gm_b16_8 t57 = gm_l3;
        gm_l8 = t57;
        gm_l9 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t59 = gm_l9;
                uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t61 = (t59 < t60);
                if (!t61) {
                    goto gm_lb14;
                }
                {
                    void * t62 = GM_LD(void *, ((uint8_t *)&gm_l8));
                    uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint64_t t64 = gm_l9;
                    {
                        {
                            {
                                memmove(((uint8_t *)&gm_l10), (((uint8_t *)t62) + (uintptr_t)t64 * 20), 20);
                            }
                            F.l11 = ((uint8_t)0);
                            void * t65 = F.l0;
                            void * t66 = GM_LD(void *, (((uint8_t *)t65) + 384));
                            gm_t88rcucg1b7uk t67 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l10));
                            gm_closure t68 = ((gm_closure){(void *)gm_f_fn_maujclc, (void *)&F.h, cx});
                            gm_f_walk_v858co7(t66, GM_CONV(gm_csguankko4lmhd, t67), t68);
                            if (gm_unw.kind) {
                                goto gm_ll58;
                            }
                            uint8_t t69 = F.l11;
                            uint8_t t70 = (uint8_t)!t69;
                            if (t70) {
                                goto gm_lb16;
                            }
                            void * t71 = F.l0;
                            gm_t88rcucg1b7uk t72 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l10) + 4));
                            gm_tl874t2atnlh3 t73 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l10) + 8));
                            gm_t88rcucg1b7uk t74 = gm_f_settle_h9ikvs5((void *)NULL, cx, NULL, t71, t72, t73);
                            if (gm_unw.kind) {
                                goto gm_ll58;
                            }
                            gm_l12 = t74;
                            {
                                gm_trqfvmjtt4sij t75;
                                gm_f_list_oalq03d((void *)&t75, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ll58;
                                }
                                F.l13 = t75;
                            }
                            void * t76 = F.l0;
                            void * t77 = GM_LD(void *, (((uint8_t *)t76) + 384));
                            gm_t88rcucg1b7uk t78 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l10));
                            gm_t88rcucg1b7uk t79 = gm_l12;
                            void * t80 = (void *)((uint8_t *)&F.l13);
                            gm_b0_1 t81 = gm_f_match_params_6vndkud((void *)NULL, cx, NULL, t77, t78, t79, t80);
                            if (gm_unw.kind) {
                                goto gm_ll58;
                            }
                            gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                            gm_l14 = t82;
                            gm_l15 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t84 = gm_l15;
                                    uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                    uint8_t t86 = (t84 < t85);
                                    if (!t86) {
                                        goto gm_lb19;
                                    }
                                    {
                                        void * t87 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                        uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                        uint64_t t89 = gm_l15;
                                        {
                                            {
                                                gm_tplpbqf3duvn3 t90 = GM_LD(gm_tplpbqf3duvn3, (((uint8_t *)t87) + (uintptr_t)t89 * 8));
                                                gm_l16 = t90;
                                                void * t91 = F.l2;
                                                gm_b16_8 t92 = GM_LD(gm_b16_8, ((uint8_t *)t91));
                                                gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&t92));
                                                uint32_t t94 = GM_LD(uint32_t, ((uint8_t *)&gm_l16));
                                                gm_tkn42u7na3t81 t95 = gm_f_bound_to_5c11t0h(t93, t94);
                                                gm_l22 = t95;
                                                {
                                                    {
                                                        uint8_t t96 = (uint8_t)((((uint8_t *)&gm_l22))[4] != 0);
                                                        if (t96) {
                                                            goto gm_lb25;
                                                        }
                                                        gm_l21 = ((uint8_t)1);
                                                        goto gm_lb24;
                                                    }
gm_lb25:;
                                                    {
                                                        gm_l21 = ((uint8_t)0);
                                                        goto gm_lb24;
                                                    }
gm_lb26:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 316, 20);
                                                }
gm_lb24:;
                                                uint8_t t97 = gm_l21;
                                                if (t97) {
                                                    void * t98 = F.l2;
                                                    gm_tplpbqf3duvn3 t99 = gm_l16;
                                                    gm_b0_1 t100 = gm_f_push_h69n5fi((void *)NULL, cx, NULL, t98, t99);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll83;
                                                    }
                                                }
                                                goto gm_lb22;
                                            }
gm_lb23:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 315, 13);
                                        }
gm_lb22:;
                                    }
gm_lb21:;
                                    uint64_t t101 = gm_l15;
                                    uint64_t r102; bool o103 = __builtin_add_overflow(t101, ((uint64_t)1ULL), &r102);
                                    uint64_t t104 = r102;
                                    gm_l15 = t104;
                                }
                            }
                            goto gm_ls105;
gm_ll83:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                                if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb19; }
                                if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb21; }
                            }
                            goto gm_ll58;
gm_ls105:;
gm_lb19:;
                            goto gm_lb17;
                        }
gm_lb18:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 306, 9);
                    }
gm_lb17:;
                }
gm_lb16:;
                uint64_t t106 = gm_l9;
                uint64_t r107; bool o108 = __builtin_add_overflow(t106, ((uint64_t)1ULL), &r107);
                uint64_t t109 = r107;
                gm_l9 = t109;
            }
        }
        goto gm_ls110;
gm_ll58:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb14; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb16; }
        }
        goto gm_lad;
gm_ls110:;
gm_lb14:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_bind_unit_defaults_htn8poj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, void * a3) {
    struct gm_fr_bind_unit_defaults_htn8poj F;
    void * gm_l0; /* cx */
    void * gm_l1; /* sig */
    gm_b16_8 gm_l2; /* values */
    void * gm_l3; /* binds */
    void * gm_l4; /* tys */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    uint32_t gm_l9; /* pid */
    void * gm_l10; /* d */
    gm_b16_8 gm_l11; /* elems */
    GM_STACK_CHECK(&F, 605u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tgsvmddj3e85e gm_l12;
    gm_t53at80pfdus3 gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    gm_tkn42u7na3t81 gm_l16;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, (((uint8_t *)t17) + 384));
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    gm_l4 = t19;
    void * t20 = gm_l1;
    gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)t20) + 40));
    gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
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
                {
                    uint64_t t26 = gm_l6;
                    void * t27 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t29 = gm_l6;
                    gm_t5v0c8ia6a5mo t30 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t27) + (uintptr_t)t29 * 56));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l12 + 0), t26);
                    GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l12 + 8), t30);
                }
                {
                    {
                        uint64_t t31 = GM_LD(uint64_t, ((uint8_t *)&gm_l12));
                        gm_l7 = t31;
                        memmove(((uint8_t *)&F.l8), (((uint8_t *)&gm_l12) + 8), 56);
                        {
                            {
                                void * t32 = gm_l4;
                                gm_t88rcucg1b7uk t33 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l8) + 16));
                                gm_f_kind_jcnt4hm((void *)&gm_l13, t32, GM_CONV(gm_csguankko4lmhd, t33));
                                uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
                                uint8_t t35 = (uint8_t)(t34 == ((uint8_t)19ULL));
                                if (!t35) {
                                    goto gm_lb7;
                                }
                                uint32_t t36 = GM_LD(uint32_t, (((uint8_t *)&gm_l13) + 8));
                                gm_l9 = t36;
                                void * t37 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                uint64_t t39 = gm_l7;
                                if ((uintptr_t)t39 >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)t39, t38, gm_srcrorgjlg51brd, 328, 12);
                                {
                                    {
                                        uint8_t t40 = (uint8_t)(GM_LD(void *, (((uint8_t *)t37) + (uintptr_t)t39 * 8)) != 0);
                                        if (t40) {
                                            goto gm_lb9;
                                        }
                                        gm_l14 = ((uint8_t)0);
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        gm_l14 = ((uint8_t)1);
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 328, 12);
                                }
gm_lb8:;
                                uint8_t t41 = gm_l14;
                                if (t41) {
                                    goto gm_lb3;
                                }
                                uint8_t t42 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l8) + 32)) != 0);
                                if (t42) {
                                    void * t43 = GM_LD(void *, (((uint8_t *)&F.l8) + 32));
                                    gm_l10 = t43;
                                } else {
                                    goto gm_lb3;
                                }
                                {
                                    {
                                        void * t44 = gm_l10;
                                        uint8_t t45 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                                        uint8_t t46 = (uint8_t)(t45 == ((uint8_t)10ULL));
                                        if (!t46) {
                                            goto gm_lb12;
                                        }
                                        gm_b16_8 t47 = GM_LD(gm_b16_8, ((((uint8_t *)t44) + 8) + 8));
                                        gm_l11 = t47;
                                        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                        uint8_t t49 = ((t48 == ((uint64_t)0ULL)));
                                        if (!t49) {
                                            goto gm_lb12;
                                        }
                                        void * t50 = gm_l3;
                                        gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)t50));
                                        gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
                                        uint32_t t53 = gm_l9;
                                        gm_tkn42u7na3t81 t54 = gm_f_bound_to_5c11t0h(t52, t53);
                                        gm_l16 = t54;
                                        {
                                            {
                                                uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l16))[4] != 0);
                                                if (t55) {
                                                    goto gm_lb14;
                                                }
                                                gm_l15 = ((uint8_t)1);
                                                goto gm_lb13;
                                            }
gm_lb14:;
                                            {
                                                gm_l15 = ((uint8_t)0);
                                                goto gm_lb13;
                                            }
gm_lb15:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 330, 59);
                                        }
gm_lb13:;
                                        uint8_t t56 = gm_l15;
                                        if (!t56) {
                                            goto gm_lb12;
                                        }
                                        void * t57 = gm_l3;
                                        uint32_t t58 = gm_l9;
                                        void * t59 = gm_l4;
                                        gm_t88rcucg1b7uk t60 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t59);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tplpbqf3duvn3 t61;
                                        GM_ST(uint32_t, ((uint8_t *)&t61 + 0), t58);
                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t61 + 4), t60);
                                        gm_b0_1 t62 = gm_f_push_h69n5fi((void *)NULL, cx, NULL, t57, t61);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                }
gm_lb11:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            goto gm_lb3;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 326, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t63 = gm_l6;
            uint64_t r64; bool o65 = __builtin_add_overflow(t63, ((uint64_t)1ULL), &r64);
            uint64_t t66 = r64;
            gm_l6 = t66;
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
__attribute__((aligned(4))) uint8_t gm_f_check_generic_constraint_6138rrh(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_check_generic_constraint_6138rrh F;
    void * gm_l0; /* cx */
    void * gm_l1; /* sig */
    gm_b16_8 gm_l2; /* targs */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* k */
    uint32_t gm_l8; /* pid */
    gm_t88rcucg1b7uk gm_l9; /* t */
    gm_t88rcucg1b7uk gm_l10; /* part */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l13; /* c */
    GM_STACK_CHECK(&F, 732u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tn68el8d14vku gm_l14;
    gm_tkn42u7na3t81 gm_l15;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, (((uint8_t *)t14) + 384));
    void * t16 = (void *)(((uint8_t *)t15) + 8);
    gm_l4 = t16;
    void * t17 = gm_l1;
    gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)t17) + 80));
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
    gm_l5 = t19;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l6;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                uint64_t t23 = gm_l6;
                void * t24 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t26 = gm_l6;
                uint32_t t27 = GM_LD(uint32_t, (((uint8_t *)t24) + (uintptr_t)t26 * 4));
                gm_tn68el8d14vku t28;
                GM_ST(uint32_t, (uint8_t *)&t28 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t28 + 0), t23);
                GM_ST(uint32_t, ((uint8_t *)&t28 + 8), t27);
                gm_l14 = t28;
                {
                    {
                        uint64_t t29 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
                        gm_l7 = t29;
                        uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)&gm_l14) + 8));
                        gm_l8 = t30;
                        void * t31 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = gm_l7;
                        if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_srcrorgjlg51brd, 450, 14);
                        gm_t88rcucg1b7uk t34 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t31) + (uintptr_t)t33 * 4));
                        gm_l9 = t34;
                        void * t35 = gm_l4;
                        gm_t88rcucg1b7uk t36 = gm_l9;
                        uint8_t t37 = gm_f_is_error_8k27gd1(t35, GM_CONV(gm_csguankko4lmhd, t36));
                        if (t37) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        {
                            {
                                void * t38 = gm_l0;
                                void * t39 = GM_LD(void *, (((uint8_t *)t38) + 384));
                                gm_t88rcucg1b7uk t40 = gm_l9;
                                gm_tkn42u7na3t81 t41 = gm_f_second_class_part_k6i54mk(t39, GM_CONV(gm_csguankko4lmhd, t40));
                                gm_l15 = t41;
                                uint8_t t42 = (uint8_t)((((uint8_t *)&gm_l15))[4] != 0);
                                if (!t42) {
                                    goto gm_lb7;
                                }
                                gm_t88rcucg1b7uk t43 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l15));
                                gm_l10 = t43;
                                void * t44 = gm_l0;
                                gm_tl874t2atnlh3 t45 = gm_l3;
                                void * t46 = gm_l0;
                                void * t47 = GM_LD(void *, (((uint8_t *)t46) + 384));
                                gm_t88rcucg1b7uk t48 = gm_l9;
                                gm_t88rcucg1b7uk t49 = gm_l10;
                                gm_b16_8 t50 = gm_f_not_first_class_dve75oi((void *)NULL, cx, NULL, t47, t48, t49);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t51 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t44, t45, t50);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        void * t52 = gm_l0;
                        void * t53 = GM_LD(void *, (((uint8_t *)t52) + 384));
                        uint32_t t54 = gm_l8;
                        gm_b16_8 t55 = gm_f_param_constraints_2k5fnnl(t53, t54);
                        gm_l11 = t55;
                        gm_l12 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t56 = gm_l12;
                                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                uint8_t t58 = (t56 < t57);
                                if (!t58) {
                                    goto gm_lb8;
                                }
                                {
                                    void * t59 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                    uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                    uint64_t t61 = gm_l12;
                                    {
                                        {
                                            gm_t9qkh0rsooc8d t62 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t59) + (uintptr_t)t61 * 1));
                                            gm_l13 = t62;
                                            void * t63 = gm_l0;
                                            void * t64 = GM_LD(void *, (((uint8_t *)t63) + 384));
                                            gm_t88rcucg1b7uk t65 = gm_l9;
                                            gm_t9qkh0rsooc8d t66 = gm_l13;
                                            uint8_t t67 = gm_f_satisfies_p0n2er8((void *)NULL, cx, NULL, t64, t65, t66);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            uint8_t t68 = (uint8_t)!t67;
                                            if (t68) {
                                                void * t69 = gm_l0;
                                                gm_tl874t2atnlh3 t70 = gm_l3;
                                                void * t71 = gm_l0;
                                                gm_t88rcucg1b7uk t72 = gm_l9;
                                                gm_b16_8 t73 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t71, t72);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_t9qkh0rsooc8d t74 = gm_l13;
                                                gm_b16_8 t75 = gm_f_constraint_name_ombut3o(t74);
                                                void * t76 = gm_l4;
                                                uint32_t t77 = gm_l8;
                                                gm_b16_8 t78 = gm_f_param_name_rbnop5l(t76, t77);
                                                gm_tfeab279c16rr t79;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t79 + 0), t73);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t79 + 16), t75);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t79 + 32), t78);
                                                gm_b16_8 t80 = gm_f_format_d2d7bae((void *)NULL, cx, NULL, &t79);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&t80));
                                                gm_b0_1 t82 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t69, t70, t81);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb11;
                                        }
gm_lb12:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 453, 9);
                                    }
gm_lb11:;
                                }
gm_lb10:;
                                uint64_t t83 = gm_l12;
                                uint64_t r84; bool o85 = __builtin_add_overflow(t83, ((uint64_t)1ULL), &r84);
                                uint64_t t86 = r84;
                                gm_l12 = t86;
                            }
                        }
gm_lb8:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 449, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t87 = gm_l6;
            uint64_t r88; bool o89 = __builtin_add_overflow(t87, ((uint64_t)1ULL), &r88);
            uint64_t t90 = r88;
            gm_l6 = t90;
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
inline __attribute__((aligned(4))) uint8_t gm_f_clearly_value_f7icrt5(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_clearly_value_f7icrt5 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t08olq97rscn3 gm_l2; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 221u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    uint8_t gm_l5;
    gm_trf21hcupcc4r gm_l6;
    uint8_t gm_l7;
    void * t16 = gm_l1;
    {
        {
            uint8_t t17 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)6ULL));
            if (!t18) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l2), ((((uint8_t *)t16) + 8) + 8), 32);
            {
                {
                    {
                        void * t19 = gm_l0;
                        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
                        gm_f_lookup_local_6f38t7p((void *)&gm_l6, t19, t20);
                    }
                    uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l6))[112] != 0);
                    if (!t21) {
                        goto gm_lb4;
                    }
                    {
                        memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l6), 112);
                    }
                    {
                        {
                            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)5ULL));
                            if (!t23) {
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
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 715, 55);
                    }
gm_lb5:;
                    uint8_t t24 = gm_l7;
                    gm_l5 = t24;
                    goto gm_lb3;
                }
gm_lb4:;
                gm_l5 = ((uint8_t)0);
            }
gm_lb3:;
            uint8_t t25 = gm_l5;
            gm_l4 = t25;
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
                    uint8_t t27 = (uint8_t)(t26 == ((uint8_t)0ULL));
                    if (!t27) {
                        goto gm_lb10;
                    }
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    uint8_t t28 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
                    uint8_t t29 = (uint8_t)(t28 == ((uint8_t)1ULL));
                    if (!t29) {
                        goto gm_lb11;
                    }
                    goto gm_lb9;
                }
gm_lb11:;
                {
                    uint8_t t30 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
                    uint8_t t31 = (uint8_t)(t30 == ((uint8_t)2ULL));
                    if (!t31) {
                        goto gm_lb12;
                    }
                    goto gm_lb9;
                }
gm_lb12:;
                {
                    uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
                    uint8_t t33 = (uint8_t)(t32 == ((uint8_t)3ULL));
                    if (!t33) {
                        goto gm_lb13;
                    }
                    goto gm_lb9;
                }
gm_lb13:;
                goto gm_lb8;
            }
gm_lb9:;
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb8:;
        {
            gm_l4 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb14:;
        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 714, 63);
    }
gm_lb1:;
    uint8_t t34 = gm_l4;
    F.ret = t34;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_coerce_generic_args_9ald24q(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_coerce_generic_args_9ald24q F;
    void * gm_l0; /* cx */
    void * gm_l1; /* sig */
    gm_b16_8 gm_l2; /* values */
    gm_b16_8 gm_l3; /* map */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    gm_t88rcucg1b7uk gm_l11; /* pty */
    void * gm_l12; /* v */
    void * gm_l13; /* d */
    GM_STACK_CHECK(&F, 842u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tgsvmddj3e85e gm_l14;
    uint8_t gm_l15;
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_vp1djv1_2((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t14;
    }
    {
        gm_trqfvmjtt4sij t15;
        gm_f_list_5dhgg4i((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t15;
    }
    void * t16 = gm_l1;
    gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)t16) + 40));
    gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&t17));
    gm_l7 = t18;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t19 = gm_l8;
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t22 = gm_l8;
                    void * t23 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t25 = gm_l8;
                    gm_t5v0c8ia6a5mo t26 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t23) + (uintptr_t)t25 * 56));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l14 + 0), t22);
                    GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l14 + 8), t26);
                }
                {
                    {
                        uint64_t t27 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
                        gm_l9 = t27;
                        memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l14) + 8), 56);
                        void * t28 = (void *)((uint8_t *)&F.l6);
                        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                        gm_b0_1 t30 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t28, t29);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            {
                                uint8_t t31 = (uint8_t)(((((uint8_t *)&F.l10) + 40))[4] != 0);
                                if (t31) {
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
                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 471, 12);
                        }
gm_lb6:;
                        uint8_t t32 = gm_l15;
                        if (t32) {
                            goto gm_lb3;
                        }
                        void * t33 = gm_l0;
                        void * t34 = GM_LD(void *, (((uint8_t *)t33) + 384));
                        gm_t88rcucg1b7uk t35 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 16));
                        gm_b16_8 t36 = gm_l3;
                        gm_t88rcucg1b7uk t37 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t34, t35, t36);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l11 = t37;
                        {
                            {
                                void * t38 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                uint64_t t40 = gm_l9;
                                if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_srcrorgjlg51brd, 473, 18);
                                uint8_t t41 = (uint8_t)(GM_LD(void *, (((uint8_t *)t38) + (uintptr_t)t40 * 8)) != 0);
                                if (!t41) {
                                    goto gm_lb10;
                                }
                                void * t42 = GM_LD(void *, (((uint8_t *)t38) + (uintptr_t)t40 * 8));
                                gm_l12 = t42;
                                void * t43 = (void *)((uint8_t *)&F.l5);
                                void * t44 = gm_l0;
                                void * t45 = gm_l12;
                                gm_t88rcucg1b7uk t46 = gm_l11;
                                void * t47 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t44, t45, t46);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t48 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t43, &(*(gm_th7vjdre624ls *)((uint8_t *)t47)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb9;
                            }
gm_lb10:;
                            {
                                {
                                    uint8_t t49 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l10) + 32)) != 0);
                                    if (!t49) {
                                        goto gm_lb12;
                                    }
                                    void * t50 = GM_LD(void *, (((uint8_t *)&F.l10) + 32));
                                    gm_l13 = t50;
                                    void * t51 = (void *)((uint8_t *)&F.l5);
                                    void * t52 = gm_l0;
                                    void * t53 = (void *)((uint8_t *)&F.l10);
                                    void * t54 = gm_l1;
                                    uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)t54) + 32));
                                    void * t56 = gm_l13;
                                    gm_t88rcucg1b7uk t57 = gm_l11;
                                    gm_tl874t2atnlh3 t58 = gm_l4;
                                    void * t59 = gm_f_param_default_h93ci1m((void *)NULL, cx, NULL, t52, t53, t55, t56, t57, t58);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t60 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t51, &(*(gm_th7vjdre624ls *)((uint8_t *)t59)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb11;
                                }
gm_lb12:;
                                void * t61 = gm_l0;
                                gm_tl874t2atnlh3 t62 = gm_l4;
                                gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                                gm_tnpifv20irnph t64;
                                GM_ST(gm_b16_8, ((uint8_t *)&t64 + 0), t63);
                                gm_b16_8 t65 = gm_f_format_qk20moi((void *)NULL, cx, NULL, t64);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
                                gm_b0_1 t67 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t61, t62, t66);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t68 = (void *)((uint8_t *)&F.l5);
                                void * t69 = gm_l0;
                                void * t70 = GM_LD(void *, (((uint8_t *)t69) + 384));
                                gm_tl874t2atnlh3 t71 = gm_l4;
                                void * t72 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t70, t71);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t73 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t68, &(*(gm_th7vjdre624ls *)((uint8_t *)t72)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
gm_lb11:;
                        }
gm_lb9:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 469, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t74 = gm_l8;
            uint64_t r75; bool o76 = __builtin_add_overflow(t74, ((uint64_t)1ULL), &r75);
            uint64_t t77 = r75;
            gm_l8 = t77;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t78 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
        gm_trqfvmjtt4sij t79 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l6));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_td7pkamr64l0c *)gm_out) + 0), t78);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_td7pkamr64l0c *)gm_out) + 40), t79);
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
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_comptime_arg_vtq6sop(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2) {
    struct gm_fr_comptime_arg_vtq6sop F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    void * gm_l2; /* e */
    gm_t08olq97rscn3 gm_l3; /* id */
    GM_STACK_CHECK(&F, 383u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_trf21hcupcc4r gm_l5;
    uint8_t gm_l6;
    {
        {
            void * t11 = gm_l2;
            uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)6ULL));
            if (!t13) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l3), ((((uint8_t *)t11) + 8) + 8), 32);
            {
                {
                    {
                        void * t14 = gm_l0;
                        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                        gm_f_lookup_local_6f38t7p((void *)&gm_l5, t14, t15);
                    }
                    uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l5))[112] != 0);
                    if (!t16) {
                        goto gm_lb4;
                    }
                    {
                        memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l5), 112);
                    }
                    {
                        {
                            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)3ULL));
                            if (!t18) {
                                goto gm_lb6;
                            }
                            gm_l6 = ((uint8_t)0);
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)1ULL));
                            if (!t20) {
                                goto gm_lb7;
                            }
                            gm_l6 = ((uint8_t)0);
                            goto gm_lb5;
                        }
gm_lb7:;
                        {
                            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)4ULL));
                            if (!t22) {
                                goto gm_lb8;
                            }
                            gm_l6 = ((uint8_t)0);
                            goto gm_lb5;
                        }
gm_lb8:;
                        {
                            gm_l6 = ((uint8_t)1);
                            goto gm_lb5;
                        }
gm_lb9:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 542, 47);
                    }
gm_lb5:;
                    uint8_t t23 = gm_l6;
                    if (!t23) {
                        goto gm_lb4;
                    }
                    void * t24 = gm_l0;
                    void * t25 = gm_l2;
                    gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t25) + 80));
                    gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                    gm_tnpifv20irnph t28;
                    GM_ST(gm_b16_8, ((uint8_t *)&t28 + 0), t27);
                    gm_b16_8 t29 = gm_f_format_8tl219j((void *)NULL, cx, NULL, t28);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&t29));
                    gm_b0_1 t31 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t24, t26, t30);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tkn42u7na3t81 t32;
                    memset(&t32, 0, sizeof t32);
                    F.ret = t32;
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t33 = gm_l0;
    void * t34 = GM_LD(void *, (((uint8_t *)t33) + 384));
    void * t35 = gm_l0;
    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)t35) + 392));
    gm_t88rcucg1b7uk t37 = gm_l1;
    void * t38 = gm_l2;
    gm_tkn42u7na3t81 t39 = gm_f_comptime_value_l5orc93((void *)NULL, cx, NULL, t34, t36, t37, t38);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t39;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_denotes_type_jgfet92(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_denotes_type_jgfet92 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    void * gm_l2; /* inner */
    gm_t08olq97rscn3 gm_l3; /* id */
    GM_STACK_CHECK(&F, 447u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l5;
    uint8_t gm_l6;
    gm_trf21hcupcc4r gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    gm_tkn42u7na3t81 gm_l10;
    uint8_t gm_l11;
    gm_tkn42u7na3t81 gm_l12;
    uint8_t gm_l13;
    gm_tkn42u7na3t81 gm_l14;
    void * t23 = gm_l1;
    {
        {
            uint8_t t24 = GM_LD(uint8_t, ((((uint8_t *)t23) + 8) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)9ULL));
            if (!t25) {
                goto gm_lb2;
            }
            void * t26 = GM_LD(void *, ((((uint8_t *)t23) + 8) + 8));
            gm_l2 = t26;
            void * t27 = gm_l0;
            void * t28 = gm_l2;
            uint8_t t29 = gm_f_denotes_type_jgfet92((void *)NULL, cx, NULL, t27, t28);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t29;
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t30 = GM_LD(uint8_t, ((((uint8_t *)t23) + 8) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)6ULL));
            if (!t31) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&gm_l3), ((((uint8_t *)t23) + 8) + 8), 32);
            }
            {
                void * t32 = gm_l0;
                gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                gm_f_lookup_local_6f38t7p((void *)&gm_l7, t32, t33);
            }
            {
                {
                    uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l7))[112] != 0);
                    if (t34) {
                        goto gm_lb5;
                    }
                    gm_l6 = ((uint8_t)0);
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    gm_l6 = ((uint8_t)1);
                    goto gm_lb4;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 725, 16);
            }
gm_lb4:;
            uint8_t t35 = gm_l6;
            if (t35) {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            void * t36 = gm_l0;
            void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
            gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
            gm_tkn42u7na3t81 t39 = gm_f_type_param_3av4r8i(t37, t38);
            gm_l10 = t39;
            {
                {
                    uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l10))[4] != 0);
                    if (t40) {
                        goto gm_lb8;
                    }
                    gm_l9 = ((uint8_t)0);
                    goto gm_lb7;
                }
gm_lb8:;
                {
                    gm_l9 = ((uint8_t)1);
                    goto gm_lb7;
                }
gm_lb9:;
                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 726, 20);
            }
gm_lb7:;
            uint8_t t41 = gm_l9;
            if (t41) {
                gm_l8 = ((uint8_t)1);
            } else {
                void * t42 = gm_l0;
                void * t43 = gm_l1;
                gm_tkn42u7na3t81 t44 = gm_f_type_of_name_oqtujpn((void *)NULL, cx, NULL, t42, t43);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l12 = t44;
                {
                    {
                        uint8_t t45 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
                        if (t45) {
                            goto gm_lb11;
                        }
                        gm_l11 = ((uint8_t)0);
                        goto gm_lb10;
                    }
gm_lb11:;
                    {
                        gm_l11 = ((uint8_t)1);
                        goto gm_lb10;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 726, 60);
                }
gm_lb10:;
                uint8_t t46 = gm_l11;
                gm_l8 = t46;
            }
            uint8_t t47 = gm_l8;
            F.ret = t47;
            goto gm_fret;
        }
gm_lb3:;
        {
            {
                {
                    uint8_t t48 = GM_LD(uint8_t, ((((uint8_t *)t23) + 8) + 0));
                    uint8_t t49 = (uint8_t)(t48 == ((uint8_t)18ULL));
                    if (!t49) {
                        goto gm_lb15;
                    }
                    goto gm_lb14;
                }
gm_lb15:;
                {
                    uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t23) + 8) + 0));
                    uint8_t t51 = (uint8_t)(t50 == ((uint8_t)21ULL));
                    if (!t51) {
                        goto gm_lb16;
                    }
                    goto gm_lb14;
                }
gm_lb16:;
                goto gm_lb13;
            }
gm_lb14:;
            void * t52 = gm_l0;
            void * t53 = gm_l1;
            gm_tkn42u7na3t81 t54 = gm_f_type_of_name_oqtujpn((void *)NULL, cx, NULL, t52, t53);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l14 = t54;
            {
                {
                    uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l14))[4] != 0);
                    if (t55) {
                        goto gm_lb18;
                    }
                    gm_l13 = ((uint8_t)0);
                    goto gm_lb17;
                }
gm_lb18:;
                {
                    gm_l13 = ((uint8_t)1);
                    goto gm_lb17;
                }
gm_lb19:;
                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 728, 41);
            }
gm_lb17:;
            uint8_t t56 = gm_l13;
            F.ret = t56;
            goto gm_fret;
        }
gm_lb13:;
        {
            uint8_t t57 = GM_LD(uint8_t, ((((uint8_t *)t23) + 8) + 0));
            uint8_t t58 = (uint8_t)(t57 == ((uint8_t)48ULL));
            if (!t58) {
                goto gm_lb20;
            }
            memmove(((uint8_t *)&F.l4), ((((uint8_t *)t23) + 8) + 8), 56);
            gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
            gm_b16_8 t60;
            GM_ST(void *, (uint8_t *)&t60, (void *)(gm_slbgk65sat4bm));
            GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(7));
            uint8_t t61 = (gm_eq0iqiubfm7e(((uint8_t *)&t59), ((uint8_t *)&t60)));
            F.ret = t61;
            goto gm_fret;
        }
gm_lb20:;
        {
            void * t62 = gm_l0;
            void * t63 = GM_LD(void *, (((uint8_t *)t62) + 384));
            void * t64 = gm_l0;
            uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)t64) + 392));
            void * t66 = gm_l1;
            uint8_t t67 = gm_f_looks_like_type_ho5qv1k((void *)NULL, cx, NULL, t63, t65, t66);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t67;
            goto gm_fret;
        }
gm_lb21:;
        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 722, 5);
    }
gm_lb1:;
    uint8_t t68 = gm_l5;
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
inline __attribute__((aligned(4))) uint8_t gm_f_effect_args_name_jgklot1(void * a0, void * a1, uint32_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_effect_args_name_jgklot1 F;
    void * gm_l1; /* e */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_t88rcucg1b7uk gm_l7; /* t */
    GM_STACK_CHECK(&F, 175u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    void * t9 = gm_l1;
    uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)t9));
    uint8_t t11 = ((t10 == ((uint32_t)0ULL)));
    if (t11) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    F.l3 = ((uint8_t)0);
    void * t12 = gm_l1;
    gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t12) + 8));
    gm_l4 = t13;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l5;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t20 = gm_l5;
                {
                    {
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)t18) + (uintptr_t)t20 * 40), 40);
                        {
                            {
                                uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                uint8_t t22 = (uint8_t)(t21 == ((uint8_t)0ULL));
                                if (!t22) {
                                    goto gm_lb7;
                                }
                                gm_t88rcucg1b7uk t23 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l6) + 8));
                                gm_l7 = t23;
                                void * t24 = F.l0;
                                gm_t88rcucg1b7uk t25 = gm_l7;
                                gm_closure t26 = ((gm_closure){(void *)gm_f_fn_tvi1aj4, (void *)&F.h, cx});
                                gm_f_walk_v858co7(t24, GM_CONV(gm_csguankko4lmhd, t25), t26);
                                if (gm_unw.kind) {
                                    goto gm_ll14;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            goto gm_lb3;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 634, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t27 = gm_l5;
            uint64_t r28; bool o29 = __builtin_add_overflow(t27, ((uint64_t)1ULL), &r28);
            uint64_t t30 = r28;
            gm_l5 = t30;
        }
    }
    goto gm_ls31;
gm_ll14:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls31:;
gm_lb1:;
    uint8_t t32 = F.l3;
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_first_runtime_param_235q6pp(void * a0, uint8_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_first_runtime_param_235q6pp F;
    void * gm_l0; /* sig */
    uint8_t gm_l1; /* has_receiver */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 367u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tgsvmddj3e85e gm_l6;
    uint8_t gm_l7;
    uint8_t t10 = gm_l1;
    uint8_t t11 = (uint8_t)!t10;
    if (t11) {
        gm_tf5srh4mp4b3i t12;
        memset(&t12, 0, sizeof t12);
        F.ret = t12;
        goto gm_fret;
    }
    void * t13 = gm_l0;
    gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)t13) + 40));
    gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
    gm_l2 = t15;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t16 = gm_l3;
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t19 = gm_l3;
                    void * t20 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t22 = gm_l3;
                    gm_t5v0c8ia6a5mo t23 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t20) + (uintptr_t)t22 * 56));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l6 + 0), t19);
                    GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l6 + 8), t23);
                }
                {
                    {
                        uint64_t t24 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l4 = t24;
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l6) + 8), 56);
                        {
                            {
                                uint8_t t25 = (uint8_t)(((((uint8_t *)&F.l5) + 40))[4] != 0);
                                if (t25) {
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
                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 30, 12);
                        }
gm_lb6:;
                        uint8_t t26 = gm_l7;
                        if (t26) {
                            uint64_t t27 = gm_l4;
                            gm_tf5srh4mp4b3i t28;
                            GM_ST(uint8_t, (uint8_t *)&t28 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t28 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t28 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t28), t27);
                            ((uint8_t *)&t28)[8] = 1;
                            F.ret = t28;
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 29, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t29 = gm_l3;
            uint64_t r30; bool o31 = __builtin_add_overflow(t29, ((uint64_t)1ULL), &r30);
            uint64_t t32 = r30;
            gm_l3 = t32;
        }
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t33;
    memset(&t33, 0, sizeof t33);
    F.ret = t33;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint8_t gm_f_fn_8roqsm7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_dbvceo9(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_fn_dbvceo9 F;
    gm_t88rcucg1b7uk gm_l0; /* x */
    uint32_t gm_l1; /* q */
    GM_STACK_CHECK_SHALLOW(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t53at80pfdus3 gm_l2;
    {
        {
            void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_generic_call_packed_h7ssi9n *)((&F.h)->up))->l0));
            void * t5 = GM_LD(void *, (((uint8_t *)t4) + 384));
            void * t6 = (void *)(((uint8_t *)t5) + 8);
            gm_t88rcucg1b7uk t7 = gm_l0;
            gm_f_kind_jcnt4hm((void *)&gm_l2, t6, GM_CONV(gm_csguankko4lmhd, t7));
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)19ULL));
            if (!t9) {
                goto gm_lb2;
            }
            uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
            gm_l1 = t10;
            uint32_t t11 = gm_l1;
            gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_generic_call_packed_h7ssi9n *)((&F.h)->up))->l55));
            uint8_t t13 = 0;
            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t12) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t12))) + i * 4, ((uint8_t *)&t11))) { t13 = 1; break; }
            uint8_t t14 = (uint8_t)(!t13);
            if (!t14) {
                goto gm_lb2;
            }
            GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_generic_call_packed_h7ssi9n *)((&F.h)->up))->l79), ((uint8_t)1));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_gnv5vqe(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_fn_gnv5vqe F;
    gm_t88rcucg1b7uk gm_l0; /* x */
    uint32_t gm_l1; /* q */
    GM_STACK_CHECK_SHALLOW(&F, 175u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t53at80pfdus3 gm_l2;
    uint8_t gm_l3;
    gm_tkn42u7na3t81 gm_l4;
    {
        {
            void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_generic_call_packed_h7ssi9n *)((&F.h)->up))->l0));
            void * t8 = GM_LD(void *, (((uint8_t *)t7) + 384));
            void * t9 = (void *)(((uint8_t *)t8) + 8);
            gm_t88rcucg1b7uk t10 = gm_l0;
            gm_f_kind_jcnt4hm((void *)&gm_l2, t9, GM_CONV(gm_csguankko4lmhd, t10));
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)19ULL));
            if (!t12) {
                goto gm_lb2;
            }
            uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
            gm_l1 = t13;
            uint32_t t14 = gm_l1;
            gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&((struct gm_fr_generic_call_packed_h7ssi9n *)((&F.h)->up))->l6) + 80));
            uint8_t t16 = 0;
            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t15) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t15))) + i * 4, ((uint8_t *)&t14))) { t16 = 1; break; }
            uint8_t t17 = (uint8_t)(t16);
            if (!t17) {
                goto gm_lb2;
            }
            gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_generic_call_packed_h7ssi9n *)((&F.h)->up))->l26));
            gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
            uint32_t t20 = gm_l1;
            gm_tkn42u7na3t81 t21 = gm_f_bound_to_5c11t0h(t19, t20);
            gm_l4 = t21;
            {
                {
                    uint8_t t22 = (uint8_t)((((uint8_t *)&gm_l4))[4] != 0);
                    if (t22) {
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
                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 174, 72);
            }
gm_lb3:;
            uint8_t t23 = gm_l3;
            if (!t23) {
                goto gm_lb2;
            }
            GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_generic_call_packed_h7ssi9n *)((&F.h)->up))->l69), ((uint8_t)1));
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
extern __attribute__((aligned(4))) uint8_t gm_f_fn_k2nqlk3(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_maujclc(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_fn_maujclc F;
    gm_t88rcucg1b7uk gm_l0; /* x */
    uint32_t gm_l1; /* q */
    GM_STACK_CHECK_SHALLOW(&F, 191u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t53at80pfdus3 gm_l2;
    uint8_t gm_l3;
    gm_tkn42u7na3t81 gm_l4;
    {
        {
            void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_bind_literal_fallbacks_r2021qp *)((&F.h)->up))->l0));
            void * t8 = GM_LD(void *, (((uint8_t *)t7) + 384));
            void * t9 = (void *)(((uint8_t *)t8) + 8);
            gm_t88rcucg1b7uk t10 = gm_l0;
            gm_f_kind_jcnt4hm((void *)&gm_l2, t9, GM_CONV(gm_csguankko4lmhd, t10));
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)19ULL));
            if (!t12) {
                goto gm_lb2;
            }
            uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
            gm_l1 = t13;
            uint32_t t14 = gm_l1;
            void * t15 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_bind_literal_fallbacks_r2021qp *)((&F.h)->up))->l1));
            gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)t15) + 80));
            uint8_t t17 = 0;
            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t16) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t16))) + i * 4, ((uint8_t *)&t14))) { t17 = 1; break; }
            uint8_t t18 = (uint8_t)(t17);
            if (!t18) {
                goto gm_lb2;
            }
            void * t19 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_bind_literal_fallbacks_r2021qp *)((&F.h)->up))->l2));
            gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)t19));
            gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
            uint32_t t22 = gm_l1;
            gm_tkn42u7na3t81 t23 = gm_f_bound_to_5c11t0h(t21, t22);
            gm_l4 = t23;
            {
                {
                    uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l4))[4] != 0);
                    if (t24) {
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
                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 309, 76);
            }
gm_lb3:;
            uint8_t t25 = gm_l3;
            if (!t25) {
                goto gm_lb2;
            }
            GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_bind_literal_fallbacks_r2021qp *)((&F.h)->up))->l11), ((uint8_t)1));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_s5mp4ph(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_fn_s5mp4ph F;
    gm_t88rcucg1b7uk gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* l */
    gm_t88rcucg1b7uk gm_l2; /* r */
    uint32_t gm_l3; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 427u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t53at80pfdus3 gm_l4;
    void * t6 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l0));
    void * t7 = (void *)(((uint8_t *)t6) + 8);
    gm_t88rcucg1b7uk t8 = gm_l0;
    gm_f_kind_jcnt4hm((void *)&gm_l4, t7, GM_CONV(gm_csguankko4lmhd, t8));
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)22ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t11 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l4) + 8) + 4));
            gm_l1 = t11;
            gm_t88rcucg1b7uk t12 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l4) + 8) + 8));
            gm_l2 = t12;
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l0));
                void * t14 = (void *)(((uint8_t *)t13) + 8);
                gm_t88rcucg1b7uk t15 = gm_l1;
                gm_t53at80pfdus3 t16;
                gm_f_kind_jcnt4hm((void *)&t16, t14, GM_CONV(gm_csguankko4lmhd, t15));
                uint32_t t17 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l3));
                uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&t16) + 0));
                uint8_t t19 = (uint8_t)(t18 == ((uint8_t)19ULL));
                if (t19) {
                    uint32_t t20 = GM_LD(uint32_t, (((uint8_t *)&t16) + 8));
                    t19 = (uint8_t)(t20 == t17);
                }
                uint8_t t21 = (uint8_t)(t19);
                gm_t53at80pfdus3 t22;
                memset(&t22, 0, sizeof t22);
                GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)19ULL));
                GM_ST(uint32_t, ((uint8_t *)&t22 + 8), t17);
                if (t21) {
                    uint32_t t23 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l12));
                    uint32_t r24; bool o25 = __builtin_add_overflow(t23, ((uint32_t)1ULL), &r24);
                    if (o25) gm_trap("integer overflow in `+`", gm_srcrorgjlg51brd, 617, 55);
                    uint32_t t26 = r24;
                    GM_ST(uint32_t, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l12), t26);
                }
            }
            {
                void * t27 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l0));
                void * t28 = (void *)(((uint8_t *)t27) + 8);
                gm_t88rcucg1b7uk t29 = gm_l2;
                gm_t53at80pfdus3 t30;
                gm_f_kind_jcnt4hm((void *)&t30, t28, GM_CONV(gm_csguankko4lmhd, t29));
                uint32_t t31 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l3));
                uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&t30) + 0));
                uint8_t t33 = (uint8_t)(t32 == ((uint8_t)19ULL));
                if (t33) {
                    uint32_t t34 = GM_LD(uint32_t, (((uint8_t *)&t30) + 8));
                    t33 = (uint8_t)(t34 == t31);
                }
                uint8_t t35 = (uint8_t)(t33);
                gm_t53at80pfdus3 t36;
                memset(&t36, 0, sizeof t36);
                GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)19ULL));
                GM_ST(uint32_t, ((uint8_t *)&t36 + 8), t31);
                if (t35) {
                    uint32_t t37 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l12));
                    uint32_t r38; bool o39 = __builtin_add_overflow(t37, ((uint32_t)1ULL), &r38);
                    if (o39) gm_trap("integer overflow in `+`", gm_srcrorgjlg51brd, 618, 55);
                    uint32_t t40 = r38;
                    GM_ST(uint32_t, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l12), t40);
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)19ULL));
            if (!t42) {
                goto gm_lb3;
            }
            uint32_t t43 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 8));
            gm_l3 = t43;
            uint32_t t44 = gm_l3;
            uint32_t t45 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l3));
            uint8_t t46 = ((t44 == t45));
            if (t46) {
                uint32_t t47 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l11));
                uint32_t r48; bool o49 = __builtin_add_overflow(t47, ((uint32_t)1ULL), &r48);
                if (o49) gm_trap("integer overflow in `+`", gm_srcrorgjlg51brd, 620, 44);
                uint32_t t50 = r48;
                GM_ST(uint32_t, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l11), t50);
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 615, 13);
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_tvi1aj4(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) void * gm_f_generic_call_2tlofdi(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_generic_call_2tlofdi F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* receiver */
    gm_b16_8 gm_l3; /* args */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_b16_8 gm_l6; /* written */
    gm_tf5srh4mp4b3i gm_l7; /* recv_index */
    uint8_t gm_l8; /* rest */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    gm_t08olq97rscn3 gm_l16; /* n */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* i */
    gm_b16_8 gm_l23; /* a */
    gm_tl874t2atnlh3 gm_l24; /* sp */
    gm_b16_8 gm_l25; /* msg */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    void * gm_l30; /* r */
    void * gm_l31; /* x */
    gm_b16_8 gm_l32; /* spread */
    void * gm_l33; /* call */
    GM_STACK_CHECK(&F, 1784u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l34;
    gm_tgsvmddj3e85e gm_l35;
    uint8_t gm_l36;
    uint8_t gm_l37;
    uint8_t gm_l38;
    gm_tck5nas0nf5v8 gm_l39;
    uint8_t gm_l40;
    gm_th2lqbo77pvsc gm_l41;
    {
        void * t37 = gm_l0;
        void * t38 = GM_LD(void *, (((uint8_t *)t37) + 384));
        void * t39 = GM_LD(void *, (((uint8_t *)t38) + 344));
        uint64_t t40 = GM_LD(uint64_t, ((((uint8_t *)t38) + 344) + 8));
        uint32_t t41 = gm_l1;
        if ((uintptr_t)t41 >= (uintptr_t)(t40)) gm_trap_index((uintptr_t)t41, t40, gm_srcrorgjlg51brd, 36, 12);
        memmove(((uint8_t *)&F.l5), (((uint8_t *)t39) + (uintptr_t)t41 * 200), 200);
        gm_b16_8 t42 = gm_l3;
        gm_l6 = t42;
        void * t43 = (void *)((uint8_t *)&F.l5);
        {
            {
                uint8_t t44 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
                if (t44) {
                    goto gm_lb2;
                }
                gm_l34 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l34 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 38, 45);
        }
gm_lb1:;
        uint8_t t45 = gm_l34;
        gm_tf5srh4mp4b3i t46 = gm_f_first_runtime_param_235q6pp(t43, t45);
        gm_l7 = t46;
        gm_l8 = ((uint8_t)0);
        gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
        gm_l9 = t47;
        gm_l10 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t48 = gm_l10;
                uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint8_t t50 = (t48 < t49);
                if (!t50) {
                    goto gm_lb4;
                }
                {
                    void * t51 = GM_LD(void *, ((uint8_t *)&gm_l9));
                    uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                    uint64_t t53 = gm_l10;
                    {
                        {
                            memmove(((uint8_t *)&F.l11), (((uint8_t *)t51) + (uintptr_t)t53 * 56), 56);
                            uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 48));
                            if (t54) {
                                gm_l8 = ((uint8_t)1);
                            }
                            goto gm_lb7;
                        }
gm_lb8:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 41, 5);
                    }
gm_lb7:;
                }
gm_lb6:;
                uint64_t t55 = gm_l10;
                uint64_t r56; bool o57 = __builtin_add_overflow(t55, ((uint64_t)1ULL), &r56);
                uint64_t t58 = r56;
                gm_l10 = t58;
            }
        }
gm_lb4:;
        uint8_t t59 = gm_l8;
        if (t59) {
            {
                gm_trqfvmjtt4sij t60;
                gm_f_list_epvducg((void *)&t60, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l12 = t60;
            }
            gm_b16_8 t61 = gm_l3;
            gm_l13 = t61;
            gm_l14 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t62 = gm_l14;
                    uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                    uint8_t t64 = (t62 < t63);
                    if (!t64) {
                        goto gm_lb9;
                    }
                    {
                        void * t65 = GM_LD(void *, ((uint8_t *)&gm_l13));
                        uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                        uint64_t t67 = gm_l14;
                        {
                            {
                                memmove(((uint8_t *)&F.l15), (((uint8_t *)t65) + (uintptr_t)t67 * 152), 152);
                                {
                                    {
                                        uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&F.l15) + 0));
                                        uint8_t t69 = (uint8_t)(t68 == ((uint8_t)1ULL));
                                        if (!t69) {
                                            goto gm_lb15;
                                        }
                                        memmove(((uint8_t *)&gm_l16), (((uint8_t *)&F.l15) + 8), 32);
                                        void * t70 = (void *)((uint8_t *)&F.l12);
                                        gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
                                        gm_b0_1 t72 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t70, t71);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb14;
                                    }
gm_lb15:;
                                }
gm_lb14:;
                                goto gm_lb12;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 46, 9);
                        }
gm_lb12:;
                    }
gm_lb11:;
                    uint64_t t73 = gm_l14;
                    uint64_t r74; bool o75 = __builtin_add_overflow(t73, ((uint64_t)1ULL), &r74);
                    uint64_t t76 = r74;
                    gm_l14 = t76;
                }
            }
gm_lb9:;
            {
                gm_trqfvmjtt4sij t77;
                gm_f_list_s83jn2q((void *)&t77, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l17 = t77;
            }
            gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
            gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&t78));
            gm_l18 = t79;
            gm_l19 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t80 = gm_l19;
                    uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                    uint8_t t82 = (t80 < t81);
                    if (!t82) {
                        goto gm_lb16;
                    }
                    {
                        {
                            uint64_t t83 = gm_l19;
                            void * t84 = GM_LD(void *, ((uint8_t *)&gm_l18));
                            uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                            uint64_t t86 = gm_l19;
                            gm_t5v0c8ia6a5mo t87 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t84) + (uintptr_t)t86 * 56));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l35 + 0), t83);
                            GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l35 + 8), t87);
                        }
                        {
                            {
                                uint64_t t88 = GM_LD(uint64_t, ((uint8_t *)&gm_l35));
                                gm_l20 = t88;
                                memmove(((uint8_t *)&F.l21), (((uint8_t *)&gm_l35) + 8), 56);
                                void * t89 = (void *)((uint8_t *)&F.l17);
                                gm_tf5srh4mp4b3i t90 = gm_l7;
                                uint64_t t91 = gm_l20;
                                gm_tf5srh4mp4b3i t92;
                                GM_ST(uint8_t, (uint8_t *)&t92 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t92 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t92 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t92), t91);
                                ((uint8_t *)&t92)[8] = 1;
                                uint8_t t93 = (!gm_eq7mri15hk78(((uint8_t *)&t90), ((uint8_t *)&t92)));
                                if (t93) {
                                    void * t94 = gm_l0;
                                    void * t95 = GM_LD(void *, (((uint8_t *)t94) + 384));
                                    void * t96 = (void *)((uint8_t *)&F.l5);
                                    uint64_t t97 = gm_l20;
                                    uint8_t t98 = gm_f_inferable_param_f80lrdi(t95, t96, t97);
                                    uint8_t t99 = (uint8_t)!t98;
                                    gm_l38 = t99;
                                } else {
                                    gm_l38 = ((uint8_t)0);
                                }
                                uint8_t t100 = gm_l38;
                                if (t100) {
                                    void * t101 = (void *)((uint8_t *)&F.l21);
                                    uint8_t t102 = gm_f_is_site_8sr7vam(t101);
                                    uint8_t t103 = (uint8_t)!t102;
                                    gm_l37 = t103;
                                } else {
                                    gm_l37 = ((uint8_t)0);
                                }
                                uint8_t t104 = gm_l37;
                                if (t104) {
                                    gm_b16_8 t105 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                                    gm_b16_8 t106 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                    uint8_t t107 = 0;
                                    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t106) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t106))) + i * 16, ((uint8_t *)&t105))) { t107 = 1; break; }
                                    uint8_t t108 = (uint8_t)(!t107);
                                    gm_l36 = t108;
                                } else {
                                    gm_l36 = ((uint8_t)0);
                                }
                                uint8_t t109 = gm_l36;
                                gm_b0_1 t110 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t89, t109);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb19;
                            }
gm_lb20:;
                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 50, 9);
                        }
gm_lb19:;
                    }
gm_lb18:;
                    uint64_t t111 = gm_l19;
                    uint64_t r112; bool o113 = __builtin_add_overflow(t111, ((uint64_t)1ULL), &r112);
                    uint64_t t114 = r112;
                    gm_l19 = t114;
                }
            }
gm_lb16:;
            {
                {
                    {
                        gm_b16_8 t115 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
                        gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&t115));
                        gm_b16_8 t117 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                        gm_b16_8 t118 = GM_LD(gm_b16_8, ((uint8_t *)&t117));
                        gm_b16_8 t119 = gm_l3;
                        gm_tl874t2atnlh3 t120 = gm_l4;
                        gm_f_pack_rest_args_cknfrfl((void *)&gm_l39, (void *)NULL, cx, NULL, t116, t118, t119, t120);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t121 = (uint8_t)((((uint8_t *)&gm_l39))[40] != 0);
                    if (!t121) {
                        goto gm_lb22;
                    }
                    {
                        memmove(((uint8_t *)&F.l22), ((uint8_t *)&gm_l39), 40);
                    }
                    {
                        {
                            uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&F.l22) + 0));
                            uint8_t t123 = (uint8_t)(t122 == ((uint8_t)0ULL));
                            if (!t123) {
                                goto gm_lb24;
                            }
                            gm_b16_8 t124 = GM_LD(gm_b16_8, (((uint8_t *)&F.l22) + 8));
                            gm_l23 = t124;
                            gm_b16_8 t125 = gm_l23;
                            gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
                            gm_l6 = t126;
                            goto gm_lb23;
                        }
gm_lb24:;
                        {
                            uint8_t t127 = GM_LD(uint8_t, (((uint8_t *)&F.l22) + 0));
                            uint8_t t128 = (uint8_t)(t127 == ((uint8_t)1ULL));
                            if (!t128) {
                                goto gm_lb25;
                            }
                            gm_tl874t2atnlh3 t129 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l22) + 8));
                            gm_l24 = t129;
                            gm_b16_8 t130 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l22) + 8) + 16));
                            gm_l25 = t130;
                            void * t131 = gm_l0;
                            gm_tl874t2atnlh3 t132 = gm_l24;
                            gm_b16_8 t133 = gm_l25;
                            gm_b0_1 t134 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t131, t132, t133);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t135 = gm_l0;
                            void * t136 = GM_LD(void *, (((uint8_t *)t135) + 384));
                            gm_tl874t2atnlh3 t137 = gm_l4;
                            void * t138 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t136, t137);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t138;
                            goto gm_fret;
                        }
gm_lb25:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 52, 13);
                    }
gm_lb23:;
                    goto gm_lb21;
                }
gm_lb22:;
            }
gm_lb21:;
        }
    }
    {
        gm_b16_8 t139 = gm_l6;
        gm_l26 = t139;
        gm_l27 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t140 = gm_l27;
                uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                uint8_t t142 = (t140 < t141);
                if (!t142) {
                    goto gm_lb26;
                }
                {
                    void * t143 = GM_LD(void *, ((uint8_t *)&gm_l26));
                    uint64_t t144 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                    uint64_t t145 = gm_l27;
                    {
                        {
                            memmove(((uint8_t *)&F.l28), (((uint8_t *)t143) + (uintptr_t)t145 * 152), 152);
                            {
                                {
                                    uint8_t t146 = GM_LD(uint8_t, (((uint8_t *)&F.l28) + 0));
                                    uint8_t t147 = (uint8_t)(t146 == ((uint8_t)2ULL));
                                    if (!t147) {
                                        goto gm_lb32;
                                    }
                                    gm_l40 = ((uint8_t)1);
                                    goto gm_lb31;
                                }
gm_lb32:;
                                {
                                    gm_l40 = ((uint8_t)0);
                                    goto gm_lb31;
                                }
gm_lb33:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 62, 12);
                            }
gm_lb31:;
                            uint8_t t148 = gm_l40;
                            if (t148) {
                                {
                                    gm_trqfvmjtt4sij t149;
                                    gm_f_list_ir0h3tc_2((void *)&t149, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l29 = t149;
                                }
                                gm_l30 = ((void *)0);
                                {
                                    {
                                        uint8_t t150 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
                                        if (!t150) {
                                            goto gm_lb35;
                                        }
                                        void * t151 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                        gm_l31 = t151;
                                        void * t152 = gm_l0;
                                        void * t153 = gm_l31;
                                        void * t154 = (void *)((uint8_t *)&F.l29);
                                        void * t155 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t152, t153, t154);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l30 = t155;
                                        goto gm_lb34;
                                    }
gm_lb35:;
                                }
gm_lb34:;
                                {
                                    void * t156 = gm_l0;
                                    gm_b16_8 t157 = gm_l6;
                                    void * t158 = (void *)((uint8_t *)&F.l29);
                                    gm_f_spread_generic_args_8qtof2f((void *)&gm_l41, (void *)NULL, cx, NULL, t156, t157, t158);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t159 = (uint8_t)((((uint8_t *)&gm_l41))[16] != 0);
                                if (t159) {
                                    gm_b16_8 t160 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l41));
                                    gm_l32 = t160;
                                } else {
                                    void * t161 = gm_l0;
                                    void * t162 = GM_LD(void *, (((uint8_t *)t161) + 384));
                                    gm_tl874t2atnlh3 t163 = gm_l4;
                                    void * t164 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t162, t163);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t164;
                                    goto gm_fret;
                                }
                                void * t165 = gm_l0;
                                uint32_t t166 = gm_l1;
                                void * t167 = gm_l30;
                                gm_tf5srh4mp4b3i t168 = gm_l7;
                                gm_b16_8 t169 = gm_l32;
                                gm_b16_8 t170 = GM_LD(gm_b16_8, ((uint8_t *)&t169));
                                gm_tl874t2atnlh3 t171 = gm_l4;
                                void * t172 = gm_f_generic_call_packed_h7ssi9n((void *)NULL, cx, NULL, t165, t166, t167, t168, t170, t171);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l33 = t172;
                                void * t173 = gm_l33;
                                gm_t88rcucg1b7uk t174 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t173));
                                gm_b16_8 t175 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
                                void * t176 = gm_l33;
                                gm_tl874t2atnlh3 t177 = gm_l4;
                                void * t178 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t174, t175, t176, t177);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t178;
                                goto gm_fret;
                            }
                            goto gm_lb29;
                        }
gm_lb30:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 61, 5);
                    }
gm_lb29:;
                }
gm_lb28:;
                uint64_t t179 = gm_l27;
                uint64_t r180; bool o181 = __builtin_add_overflow(t179, ((uint64_t)1ULL), &r180);
                uint64_t t182 = r180;
                gm_l27 = t182;
            }
        }
gm_lb26:;
    }
    {
        void * t183 = gm_l0;
        uint32_t t184 = gm_l1;
        void * t185 = gm_l2;
        gm_tf5srh4mp4b3i t186 = gm_l7;
        gm_b16_8 t187 = gm_l6;
        gm_tl874t2atnlh3 t188 = gm_l4;
        void * t189 = gm_f_generic_call_packed_h7ssi9n((void *)NULL, cx, NULL, t183, t184, t185, t186, t187, t188);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t189;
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
__attribute__((aligned(4))) void * gm_f_generic_call_packed_h7ssi9n(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, gm_tf5srh4mp4b3i a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_generic_call_packed_h7ssi9n F;
    uint32_t gm_l1; /* f */
    void * gm_l2; /* receiver */
    gm_tf5srh4mp4b3i gm_l3; /* recv_index */
    gm_b16_8 gm_l4; /* args */
    gm_tl874t2atnlh3 gm_l5; /* span */
    void * gm_l7; /* tys */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_t08olq97rscn3 gm_l13; /* n */
    uint8_t gm_l15; /* inst_only */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* i */
    uint8_t gm_l21; /* explicit */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* i */
    uint8_t gm_l28; /* conflict */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* k */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    gm_t08olq97rscn3 gm_l40; /* nm */
    uint64_t gm_l42; /* i */
    gm_b16_8 gm_l44; /* <tmp> */
    uint64_t gm_l45; /* <tmp> */
    uint64_t gm_l48; /* <tmp> */
    uint64_t gm_l49; /* <tmp> */
    uint64_t gm_l50; /* k */
    void * gm_l51; /* src */
    uint32_t gm_l52; /* g */
    uint64_t gm_l53; /* i */
    void * gm_l54; /* r */
    gm_b16_8 gm_l56; /* <tmp> */
    uint64_t gm_l57; /* <tmp> */
    gm_tplpbqf3duvn3 gm_l58; /* b */
    uint64_t gm_l59; /* <tmp> */
    uint64_t gm_l60; /* <tmp> */
    uint64_t gm_l61; /* k */
    uint64_t gm_l62; /* i */
    void * gm_l63; /* e */
    uint32_t gm_l65; /* pid */
    gm_t88rcucg1b7uk gm_l66; /* v */
    gm_t88rcucg1b7uk gm_l67; /* expect */
    uint8_t gm_l68; /* partial */
    gm_b16_8 gm_l70; /* <tmp> */
    uint64_t gm_l71; /* <tmp> */
    uint64_t gm_l72; /* j */
    void * gm_l77; /* v */
    void * gm_l78; /* sl */
    gm_t88rcucg1b7uk gm_l80; /* t */
    gm_b16_8 gm_l82; /* <tmp> */
    uint64_t gm_l83; /* <tmp> */
    gm_tplpbqf3duvn3 gm_l84; /* b */
    gm_t88rcucg1b7uk gm_l85; /* prev */
    gm_b16_8 gm_l86; /* targs */
    gm_b16_8 gm_l88; /* <tmp> */
    uint64_t gm_l89; /* <tmp> */
    uint64_t gm_l90; /* k */
    uint32_t gm_l91; /* g */
    uint64_t gm_l93; /* i */
    gm_b16_8 gm_l94; /* <tmp> */
    uint64_t gm_l95; /* <tmp> */
    void * gm_l98; /* out */
    gm_tnpifv20irnph gm_l100; /* effects */
    gm_b16_8 gm_l101; /* pre */
    uint32_t gm_l102; /* inst */
    void * gm_l103; /* call */
    GM_STACK_CHECK(&F, 8251u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint8_t gm_l104;
    uint8_t gm_l105;
    gm_tgsvmddj3e85e gm_l106;
    uint8_t gm_l107;
    uint8_t gm_l108;
    uint8_t gm_l109;
    uint8_t gm_l110;
    gm_tgsvmddj3e85e gm_l111;
    gm_ta74l48cll4ro gm_l112;
    gm_tf5srh4mp4b3i gm_l113;
    uint8_t gm_l114;
    uint8_t gm_l115;
    uint8_t gm_l116;
    gm_tnnjeerolos0a gm_l117;
    uint8_t gm_l118;
    uint8_t gm_l119;
    uint8_t gm_l120;
    gm_tnnjeerolos0a gm_l121;
    gm_tkn42u7na3t81 gm_l122;
    gm_t53at80pfdus3 gm_l123;
    uint8_t gm_l124;
    uint8_t gm_l125;
    gm_tgsvmddj3e85e gm_l126;
    uint8_t gm_l127;
    gm_tkn42u7na3t81 gm_l128;
    uint8_t gm_l129;
    uint8_t gm_l130;
    uint8_t gm_l131;
    gm_t53at80pfdus3 gm_l132;
    uint8_t gm_l133;
    gm_t53at80pfdus3 gm_l134;
    void * gm_l135;
    gm_tkn42u7na3t81 gm_l136;
    uint8_t gm_l137;
    uint8_t gm_l138;
    gm_th2lqbo77pvsc gm_l139;
    gm_tn68el8d14vku gm_l140;
    uint8_t gm_l141;
    uint8_t gm_l142;
    {
        void * t154 = F.l0;
        void * t155 = GM_LD(void *, (((uint8_t *)t154) + 384));
        void * t156 = GM_LD(void *, (((uint8_t *)t155) + 344));
        uint64_t t157 = GM_LD(uint64_t, ((((uint8_t *)t155) + 344) + 8));
        uint32_t t158 = gm_l1;
        if ((uintptr_t)t158 >= (uintptr_t)(t157)) gm_trap_index((uintptr_t)t158, t157, gm_srcrorgjlg51brd, 78, 12);
        memmove(((uint8_t *)&F.l6), (((uint8_t *)t156) + (uintptr_t)t158 * 200), 200);
        void * t159 = F.l0;
        void * t160 = GM_LD(void *, (((uint8_t *)t159) + 384));
        void * t161 = (void *)(((uint8_t *)t160) + 8);
        gm_l7 = t161;
        gm_trqfvmjtt4sij t162;
        gm_f_list_epvducg((void *)&t162, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t162;
        gm_trqfvmjtt4sij t163;
        gm_f_list_vp1djv1((void *)&t163, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t163;
        gm_b16_8 t164 = gm_l4;
        gm_l10 = t164;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t166 = gm_l11;
                uint64_t t167 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint8_t t168 = (t166 < t167);
                if (!t168) {
                    goto gm_lb1;
                }
                {
                    void * t169 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint64_t t171 = gm_l11;
                    {
                        {
                            memmove(((uint8_t *)&F.l12), (((uint8_t *)t169) + (uintptr_t)t171 * 152), 152);
                            {
                                {
                                    uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)&F.l12) + 0));
                                    uint8_t t173 = (uint8_t)(t172 == ((uint8_t)1ULL));
                                    if (!t173) {
                                        goto gm_lb7;
                                    }
                                    memmove(((uint8_t *)&gm_l13), (((uint8_t *)&F.l12) + 8), 32);
                                    void * t174 = (void *)((uint8_t *)&F.l8);
                                    gm_b16_8 t175 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                                    gm_b0_1 t176 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t174, t175);
                                    if (gm_unw.kind) {
                                        goto gm_ll165;
                                    }
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)&F.l12) + 0));
                                    uint8_t t178 = (uint8_t)(t177 == ((uint8_t)0ULL));
                                    if (!t178) {
                                        goto gm_lb8;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l14), (((uint8_t *)&F.l12) + 8), 96);
                                    }
                                    {
                                        void * t179 = (void *)((uint8_t *)&F.l9);
                                        gm_b0_1 t180 = gm_f_push_d943vgp((void *)NULL, cx, NULL, t179, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l14)));
                                        if (gm_unw.kind) {
                                            goto gm_ll165;
                                        }
                                    }
                                    goto gm_lb6;
                                }
gm_lb8:;
                                {
                                    uint8_t t181 = GM_LD(uint8_t, (((uint8_t *)&F.l12) + 0));
                                    uint8_t t182 = (uint8_t)(t181 == ((uint8_t)2ULL));
                                    if (!t182) {
                                        goto gm_lb9;
                                    }
                                    goto gm_lb6;
                                }
gm_lb9:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 83, 9);
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 82, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t183 = gm_l11;
                uint64_t r184; bool o185 = __builtin_add_overflow(t183, ((uint64_t)1ULL), &r184);
                uint64_t t186 = r184;
                gm_l11 = t186;
            }
        }
        goto gm_ls187;
gm_ll165:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb1; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls187:;
gm_lb1:;
        {
            {
                uint8_t t188 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
                if (t188) {
                    goto gm_lb11;
                }
                gm_l105 = ((uint8_t)1);
                goto gm_lb10;
            }
gm_lb11:;
            {
                gm_l105 = ((uint8_t)0);
                goto gm_lb10;
            }
gm_lb12:;
            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 90, 18);
        }
gm_lb10:;
    }
    {
        uint8_t t189 = gm_l105;
        if (t189) {
            void * t190 = F.l0;
            void * t191 = (void *)((uint8_t *)&F.l6);
            gm_b16_8 t192 = gm_l4;
            gm_b16_8 t193 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
            gm_b16_8 t194 = GM_LD(gm_b16_8, ((uint8_t *)&t193));
            uint8_t t195 = gm_f_is_instantiation_vgsqc8f((void *)NULL, cx, NULL, t190, t191, t192, t194);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l104 = t195;
        } else {
            gm_l104 = ((uint8_t)0);
        }
        uint8_t t196 = gm_l104;
        gm_l15 = t196;
        gm_trqfvmjtt4sij t197;
        gm_f_list_5dhgg4i((void *)&t197, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l16 = t197;
        gm_b16_8 t198 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 40));
        gm_b16_8 t199 = GM_LD(gm_b16_8, ((uint8_t *)&t198));
        gm_l17 = t199;
        gm_l18 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t201 = gm_l18;
                uint64_t t202 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                uint8_t t203 = (t201 < t202);
                if (!t203) {
                    goto gm_lb13;
                }
                {
                    {
                        uint64_t t204 = gm_l18;
                        void * t205 = GM_LD(void *, ((uint8_t *)&gm_l17));
                        uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                        uint64_t t207 = gm_l18;
                        gm_t5v0c8ia6a5mo t208 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t205) + (uintptr_t)t207 * 56));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l106 + 0), t204);
                        GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l106 + 8), t208);
                    }
                    {
                        {
                            uint64_t t209 = GM_LD(uint64_t, ((uint8_t *)&gm_l106));
                            gm_l19 = t209;
                            memmove(((uint8_t *)&F.l20), (((uint8_t *)&gm_l106) + 8), 56);
                            void * t210 = F.l0;
                            void * t211 = GM_LD(void *, (((uint8_t *)t210) + 384));
                            void * t212 = (void *)((uint8_t *)&F.l6);
                            uint64_t t213 = gm_l19;
                            uint8_t t214 = gm_f_inferable_param_f80lrdi(t211, t212, t213);
                            if (t214) {
                                gm_l109 = ((uint8_t)1);
                            } else {
                                gm_b16_8 t215 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                gm_b16_8 t216 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                                uint8_t t217 = 0;
                                for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t216) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t216))) + i * 16, ((uint8_t *)&t215))) { t217 = 1; break; }
                                uint8_t t218 = (uint8_t)(t217);
                                gm_l109 = t218;
                            }
                            uint8_t t219 = gm_l109;
                            if (t219) {
                                gm_l108 = ((uint8_t)1);
                            } else {
                                gm_tf5srh4mp4b3i t220 = gm_l3;
                                uint64_t t221 = gm_l19;
                                gm_tf5srh4mp4b3i t222;
                                GM_ST(uint8_t, (uint8_t *)&t222 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t222 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t222 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t222), t221);
                                ((uint8_t *)&t222)[8] = 1;
                                uint8_t t223 = (gm_eq7mri15hk78(((uint8_t *)&t220), ((uint8_t *)&t222)));
                                gm_l108 = t223;
                            }
                            uint8_t t224 = gm_l108;
                            if (t224) {
                                gm_l107 = ((uint8_t)1);
                            } else {
                                void * t225 = (void *)((uint8_t *)&F.l20);
                                uint8_t t226 = gm_f_is_site_8sr7vam(t225);
                                gm_l107 = t226;
                            }
                            uint8_t t227 = gm_l107;
                            if (t227) {
                                goto gm_lb15;
                            }
                            void * t228 = (void *)((uint8_t *)&F.l16);
                            uint64_t t229 = gm_l19;
                            gm_b0_1 t230 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t228, t229);
                            if (gm_unw.kind) {
                                goto gm_ll200;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 95, 5);
                    }
gm_lb16:;
                }
gm_lb15:;
                uint64_t t231 = gm_l18;
                uint64_t r232; bool o233 = __builtin_add_overflow(t231, ((uint64_t)1ULL), &r232);
                uint64_t t234 = r232;
                gm_l18 = t234;
            }
        }
        goto gm_ls235;
gm_ll200:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb13; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb15; }
        }
        goto gm_lad;
gm_ls235:;
gm_lb13:;
    }
    {
        uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
        uint64_t t237 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
        uint8_t t238 = (t236 > t237);
        if (t238) {
            void * t239 = F.l0;
            void * t240 = (void *)((uint8_t *)&F.l6);
            {
                {
                    uint8_t t241 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
                    if (t241) {
                        goto gm_lb19;
                    }
                    gm_l110 = ((uint8_t)0);
                    goto gm_lb18;
                }
gm_lb19:;
                {
                    gm_l110 = ((uint8_t)1);
                    goto gm_lb18;
                }
gm_lb20:;
                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 100, 40);
            }
gm_lb18:;
            uint8_t t242 = gm_l110;
            gm_b16_8 t243 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
            gm_b16_8 t244 = GM_LD(gm_b16_8, ((uint8_t *)&t243));
            gm_b16_8 t245 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
            gm_b16_8 t246 = GM_LD(gm_b16_8, ((uint8_t *)&t245));
            uint64_t t247 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
            gm_tl874t2atnlh3 t248 = gm_l5;
            gm_b0_1 t249 = gm_f_too_many_generic_args_bs99n7s((void *)NULL, cx, NULL, t239, t240, t242, t244, t246, t247, t248);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t250 = F.l0;
            void * t251 = GM_LD(void *, (((uint8_t *)t250) + 384));
            gm_tl874t2atnlh3 t252 = gm_l5;
            void * t253 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t251, t252);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t253;
            goto gm_fret;
        }
        gm_l21 = ((uint8_t)0);
        gm_b16_8 t254 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 40));
        gm_b16_8 t255 = GM_LD(gm_b16_8, ((uint8_t *)&t254));
        gm_l22 = t255;
        gm_l23 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t257 = gm_l23;
                uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                uint8_t t259 = (t257 < t258);
                if (!t259) {
                    goto gm_lb21;
                }
                {
                    {
                        uint64_t t260 = gm_l23;
                        void * t261 = GM_LD(void *, ((uint8_t *)&gm_l22));
                        uint64_t t262 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                        uint64_t t263 = gm_l23;
                        gm_t5v0c8ia6a5mo t264 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t261) + (uintptr_t)t263 * 56));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l111 + 0), t260);
                        GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l111 + 8), t264);
                    }
                    {
                        {
                            uint64_t t265 = GM_LD(uint64_t, ((uint8_t *)&gm_l111));
                            gm_l24 = t265;
                            memmove(((uint8_t *)&F.l25), (((uint8_t *)&gm_l111) + 8), 56);
                            {
                                {
                                    void * t266 = F.l0;
                                    void * t267 = GM_LD(void *, (((uint8_t *)t266) + 384));
                                    void * t268 = (void *)((uint8_t *)&F.l6);
                                    uint64_t t269 = gm_l24;
                                    uint8_t t270 = gm_f_inferable_param_f80lrdi(t267, t268, t269);
                                    if (!t270) {
                                        goto gm_lb27;
                                    }
                                    gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&F.l25));
                                    gm_b16_8 t272 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                                    uint8_t t273 = 0;
                                    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t272) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t272))) + i * 16, ((uint8_t *)&t271))) { t273 = 1; break; }
                                    uint8_t t274 = (uint8_t)(t273);
                                    if (!t274) {
                                        goto gm_lb27;
                                    }
                                    gm_l21 = ((uint8_t)1);
                                    goto gm_lb26;
                                }
gm_lb27:;
                            }
gm_lb26:;
                            goto gm_lb24;
                        }
gm_lb25:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 106, 5);
                    }
gm_lb24:;
                }
gm_lb23:;
                uint64_t t275 = gm_l23;
                uint64_t r276; bool o277 = __builtin_add_overflow(t275, ((uint64_t)1ULL), &r276);
                uint64_t t278 = r276;
                gm_l23 = t278;
            }
        }
gm_lb21:;
    }
    {
        gm_trqfvmjtt4sij t279;
        gm_f_list_oalq03d((void *)&t279, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l26 = t279;
        gm_trqfvmjtt4sij t280;
        gm_f_list_89e90o6((void *)&t280, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l27 = t280;
        gm_l28 = ((uint8_t)0);
        gm_trqfvmjtt4sij t281;
        gm_f_list_pmp06kq((void *)&t281, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l29 = t281;
        gm_b16_8 t282 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 40));
        gm_l30 = t282;
        gm_l31 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t284 = gm_l31;
                uint64_t t285 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                uint8_t t286 = (t284 < t285);
                if (!t286) {
                    goto gm_lb28;
                }
                {
                    void * t287 = GM_LD(void *, ((uint8_t *)&gm_l30));
                    uint64_t t288 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                    uint64_t t289 = gm_l31;
                    {
                        {
                            void * t290 = (void *)((uint8_t *)&F.l29);
                            gm_b0_1 t291 = gm_f_push_r2k6rjf((void *)NULL, cx, NULL, t290, ((void *)0));
                            if (gm_unw.kind) {
                                goto gm_ll283;
                            }
                            goto gm_lb31;
                        }
gm_lb32:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 114, 5);
                    }
gm_lb31:;
                }
gm_lb30:;
                uint64_t t292 = gm_l31;
                uint64_t r293; bool o294 = __builtin_add_overflow(t292, ((uint64_t)1ULL), &r293);
                uint64_t t295 = r293;
                gm_l31 = t295;
            }
        }
        goto gm_ls296;
gm_ll283:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb28; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb30; }
        }
        goto gm_lad;
gm_ls296:;
gm_lb28:;
        gm_trqfvmjtt4sij t297;
        gm_f_list_lnmdod1((void *)&t297, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l32 = t297;
        gm_b16_8 t298 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
        gm_b16_8 t299 = GM_LD(gm_b16_8, ((uint8_t *)&t298));
        gm_l33 = t299;
        gm_l34 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t301 = gm_l34;
                uint64_t t302 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                uint8_t t303 = (t301 < t302);
                if (!t303) {
                    goto gm_lb33;
                }
                {
                    {
                        uint64_t t304 = gm_l34;
                        void * t305 = GM_LD(void *, ((uint8_t *)&gm_l33));
                        uint64_t t306 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                        uint64_t t307 = gm_l34;
                        gm_t5si4verbkncp t308 = GM_LD(gm_t5si4verbkncp, (((uint8_t *)t305) + (uintptr_t)t307 * 96));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l112 + 0), t304);
                        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&gm_l112 + 8), t308);
                    }
                    {
                        {
                            uint64_t t309 = GM_LD(uint64_t, ((uint8_t *)&gm_l112));
                            gm_l35 = t309;
                            {
                                memmove(((uint8_t *)&F.l36), (((uint8_t *)&gm_l112) + 8), 96);
                            }
                            {
                                void * t310 = (void *)((uint8_t *)&F.l32);
                                void * t311 = GM_LD(void *, ((uint8_t *)&F.l16));
                                uint64_t t312 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                uint64_t t313 = gm_l35;
                                if ((uintptr_t)t313 >= (uintptr_t)(t312)) gm_trap_index((uintptr_t)t313, t312, gm_srcrorgjlg51brd, 116, 77);
                                uint64_t t314 = GM_LD(uint64_t, (((uint8_t *)t311) + (uintptr_t)t313 * 8));
                                gm_t5si4verbkncp t315 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l36));
                                gm_tnb7d1ku7ghtb t316;
                                GM_ST(uint8_t, (uint8_t *)&t316 + 105, 0);
                                GM_ST(uint16_t, (uint8_t *)&t316 + 106, 0);
                                GM_ST(uint32_t, (uint8_t *)&t316 + 108, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t316 + 0), t314);
                                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&t316 + 8), t315);
                                GM_ST(uint8_t, ((uint8_t *)&t316 + 104), ((uint8_t)0ULL));
                                gm_b0_1 t317 = gm_f_push_0ee93e4((void *)NULL, cx, NULL, t310, &t316);
                                if (gm_unw.kind) {
                                    goto gm_ll300;
                                }
                            }
                            goto gm_lb36;
                        }
gm_lb37:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 116, 5);
                    }
gm_lb36:;
                }
gm_lb35:;
                uint64_t t318 = gm_l34;
                uint64_t r319; bool o320 = __builtin_add_overflow(t318, ((uint64_t)1ULL), &r319);
                uint64_t t321 = r319;
                gm_l34 = t321;
            }
        }
        goto gm_ls322;
gm_ll300:;
        if (gm_unw.frame == &F.h && gm_unw.label == 4) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb33; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb35; }
        }
        goto gm_lad;
gm_ls322:;
gm_lb33:;
    }
    {
        gm_b16_8 t323 = gm_l4;
        gm_l37 = t323;
        gm_l38 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t325 = gm_l38;
                uint64_t t326 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                uint8_t t327 = (t325 < t326);
                if (!t327) {
                    goto gm_lb38;
                }
                {
                    void * t328 = GM_LD(void *, ((uint8_t *)&gm_l37));
                    uint64_t t329 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                    uint64_t t330 = gm_l38;
                    {
                        {
                            memmove(((uint8_t *)&F.l39), (((uint8_t *)t328) + (uintptr_t)t330 * 152), 152);
                            {
                                {
                                    uint8_t t331 = GM_LD(uint8_t, (((uint8_t *)&F.l39) + 0));
                                    uint8_t t332 = (uint8_t)(t331 == ((uint8_t)1ULL));
                                    if (!t332) {
                                        goto gm_lb44;
                                    }
                                    {
                                        memmove(((uint8_t *)&gm_l40), (((uint8_t *)&F.l39) + 8), 32);
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l41), ((((uint8_t *)&F.l39) + 8) + 32), 96);
                                    }
                                    gm_b16_8 t333 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 40));
                                    gm_b16_8 t334 = GM_LD(gm_b16_8, ((uint8_t *)&t333));
                                    gm_b16_8 t335 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l40));
                                    gm_tf5srh4mp4b3i t336 = gm_f_param_index_78k4iut(t334, t335);
                                    gm_l113 = t336;
                                    uint8_t t337 = (uint8_t)((((uint8_t *)&gm_l113))[8] != 0);
                                    if (t337) {
                                        uint64_t t338 = GM_LD(uint64_t, ((uint8_t *)&gm_l113));
                                        gm_l42 = t338;
                                    } else {
                                        void * t339 = F.l0;
                                        gm_tl874t2atnlh3 t340 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l40) + 16));
                                        gm_b16_8 t341 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l40));
                                        gm_tnpifv20irnph t342;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t342 + 0), t341);
                                        gm_b16_8 t343 = gm_f_format_itam0lj((void *)NULL, cx, NULL, t342);
                                        if (gm_unw.kind) {
                                            goto gm_ll324;
                                        }
                                        gm_b16_8 t344 = GM_LD(gm_b16_8, ((uint8_t *)&t343));
                                        gm_b0_1 t345 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t339, t340, t344);
                                        if (gm_unw.kind) {
                                            goto gm_ll324;
                                        }
                                        goto gm_lb40;
                                    }
                                    {
                                        void * t346 = (void *)((uint8_t *)&F.l32);
                                        uint64_t t347 = gm_l42;
                                        gm_t5si4verbkncp t348 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l41));
                                        gm_tnb7d1ku7ghtb t349;
                                        GM_ST(uint8_t, (uint8_t *)&t349 + 105, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t349 + 106, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t349 + 108, 0);
                                        GM_ST(uint64_t, ((uint8_t *)&t349 + 0), t347);
                                        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&t349 + 8), t348);
                                        GM_ST(uint8_t, ((uint8_t *)&t349 + 104), ((uint8_t)0ULL));
                                        gm_b0_1 t350 = gm_f_push_0ee93e4((void *)NULL, cx, NULL, t346, &t349);
                                        if (gm_unw.kind) {
                                            goto gm_ll324;
                                        }
                                    }
                                    goto gm_lb43;
                                }
gm_lb44:;
                                goto gm_lb40;
                            }
gm_lb43:;
                            goto gm_lb41;
                        }
gm_lb42:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 117, 5);
                    }
gm_lb41:;
                }
gm_lb40:;
                uint64_t t351 = gm_l38;
                uint64_t r352; bool o353 = __builtin_add_overflow(t351, ((uint64_t)1ULL), &r352);
                uint64_t t354 = r352;
                gm_l38 = t354;
            }
        }
        goto gm_ls355;
gm_ll324:;
        if (gm_unw.frame == &F.h && gm_unw.label == 5) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb38; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb40; }
        }
        goto gm_lad;
gm_ls355:;
gm_lb38:;
        gm_trqfvmjtt4sij t356;
        gm_f_list_5dhgg4i((void *)&t356, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l43 = t356;
        gm_b16_8 t357 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
        gm_l44 = t357;
        gm_l45 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t359 = gm_l45;
                uint64_t t360 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                uint8_t t361 = (t359 < t360);
                if (!t361) {
                    goto gm_lb45;
                }
                {
                    void * t362 = GM_LD(void *, ((uint8_t *)&gm_l44));
                    uint64_t t363 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                    uint64_t t364 = gm_l45;
                    {
                        {
                            memmove(((uint8_t *)&F.l46), (((uint8_t *)t362) + (uintptr_t)t364 * 112), 112);
                            void * t365 = (void *)((uint8_t *)&F.l43);
                            uint64_t t366 = GM_LD(uint64_t, ((uint8_t *)&F.l46));
                            gm_b0_1 t367 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t365, t366);
                            if (gm_unw.kind) {
                                goto gm_ll358;
                            }
                            goto gm_lb48;
                        }
gm_lb49:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 126, 5);
                    }
gm_lb48:;
                }
gm_lb47:;
                uint64_t t368 = gm_l45;
                uint64_t r369; bool o370 = __builtin_add_overflow(t368, ((uint64_t)1ULL), &r369);
                uint64_t t371 = r369;
                gm_l45 = t371;
            }
        }
        goto gm_ls372;
gm_ll358:;
        if (gm_unw.frame == &F.h && gm_unw.label == 6) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb45; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb47; }
        }
        goto gm_lad;
gm_ls372:;
gm_lb45:;
    }
    {
        gm_trqfvmjtt4sij t373;
        gm_f_list_p2dh8s2((void *)&t373, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l47 = t373;
        gm_l49 = ((uint64_t)0ULL);
        uint64_t t374 = GM_LD(uint64_t, (((uint8_t *)&F.l32) + 8));
        gm_l48 = t374;
        {
            for (;;) {
                uint64_t t376 = gm_l49;
                uint64_t t377 = gm_l48;
                uint8_t t378 = (t376 < t377);
                if (!t378) {
                    goto gm_lb50;
                }
                {
                    {
                        {
                            uint64_t t379 = gm_l49;
                            gm_l50 = t379;
                            void * t380 = GM_LD(void *, ((uint8_t *)&F.l32));
                            uint64_t t381 = GM_LD(uint64_t, (((uint8_t *)&F.l32) + 8));
                            uint64_t t382 = gm_l50;
                            if ((uintptr_t)t382 >= (uintptr_t)(t381)) gm_trap_index((uintptr_t)t382, t381, gm_srcrorgjlg51brd, 130, 17);
                            void * t383 = (void *)(((uint8_t *)t380) + (uintptr_t)t382 * 112);
                            gm_l51 = t383;
                            void * t384 = gm_l51;
                            {
                                {
                                    void * t385 = GM_LD(void *, (((uint8_t *)&F.l6) + 40));
                                    uint64_t t386 = GM_LD(uint64_t, ((((uint8_t *)&F.l6) + 40) + 8));
                                    void * t387 = gm_l51;
                                    uint64_t t388 = GM_LD(uint64_t, ((uint8_t *)t387));
                                    if ((uintptr_t)t388 >= (uintptr_t)(t386)) gm_trap_index((uintptr_t)t388, t386, gm_srcrorgjlg51brd, 131, 29);
                                    uint8_t t389 = (uint8_t)((((((uint8_t *)t385) + (uintptr_t)t388 * 56) + 40))[4] != 0);
                                    if (!t389) {
                                        goto gm_lb56;
                                    }
                                    uint32_t t390 = GM_LD(uint32_t, ((((uint8_t *)t385) + (uintptr_t)t388 * 56) + 40));
                                    gm_l52 = t390;
                                    void * t391 = F.l0;
                                    void * t392 = GM_LD(void *, (((uint8_t *)t391) + 384));
                                    uint32_t t393 = gm_l52;
                                    gm_tnnjeerolos0a t394 = gm_f_param_kind_a0aikmb(t392, t393);
                                    gm_l117 = t394;
                                    {
                                        {
                                            uint8_t t395 = GM_LD(uint8_t, (((uint8_t *)&gm_l117) + 0));
                                            uint8_t t396 = (uint8_t)(t395 == ((uint8_t)2ULL));
                                            if (!t396) {
                                                goto gm_lb58;
                                            }
                                            gm_l116 = ((uint8_t)1);
                                            goto gm_lb57;
                                        }
gm_lb58:;
                                        {
                                            gm_l116 = ((uint8_t)0);
                                            goto gm_lb57;
                                        }
gm_lb59:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 132, 16);
                                    }
gm_lb57:;
                                    uint8_t t397 = gm_l116;
                                    if (t397) {
                                        gm_l115 = ((uint8_t)3ULL);
                                    } else {
                                        gm_l115 = ((uint8_t)0ULL);
                                    }
                                    uint8_t t398 = gm_l115;
                                    gm_l114 = t398;
                                    goto gm_lb55;
                                }
gm_lb56:;
                                void * t399 = gm_l51;
                                {
                                    {
                                        uint8_t t400 = GM_LD(uint8_t, (((((uint8_t *)t399) + 8) + 8) + 0));
                                        uint8_t t401 = (uint8_t)(t400 == ((uint8_t)35ULL));
                                        if (!t401) {
                                            goto gm_lb61;
                                        }
                                        gm_l119 = ((uint8_t)1);
                                        goto gm_lb60;
                                    }
gm_lb61:;
                                    {
                                        gm_l119 = ((uint8_t)0);
                                        goto gm_lb60;
                                    }
gm_lb62:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 133, 19);
                                }
gm_lb60:;
                                uint8_t t402 = gm_l119;
                                if (t402) {
                                    gm_l118 = ((uint8_t)2ULL);
                                } else {
                                    gm_l118 = ((uint8_t)1ULL);
                                }
                                uint8_t t403 = gm_l118;
                                gm_l114 = t403;
                            }
gm_lb55:;
                            uint8_t t404 = gm_l114;
                            GM_ST(uint8_t, (((uint8_t *)t384) + 104), t404);
                            goto gm_lb53;
                        }
gm_lb54:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 129, 5);
                    }
gm_lb53:;
                }
gm_lb52:;
                uint64_t t405 = gm_l49;
                uint64_t r406; bool o407 = __builtin_add_overflow(t405, ((uint64_t)1ULL), &r406);
                uint64_t t408 = r406;
                gm_l49 = t408;
            }
        }
gm_lb50:;
    }
    {
        gm_b16_8 t409 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
        gm_closure t410 = ((gm_closure){GM_PTR_TAG(gm_f_fn_k2nqlk3), NULL, cx});
        gm_f_stable_sort_by_3nevrtc(t409, t410);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                uint8_t t411 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
                if (!t411) {
                    goto gm_lb64;
                }
                uint64_t t412 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
                gm_l53 = t412;
                {
                    {
                        uint8_t t413 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
                        if (!t413) {
                            goto gm_lb66;
                        }
                        void * t414 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        gm_l54 = t414;
                        void * t415 = F.l0;
                        void * t416 = GM_LD(void *, (((uint8_t *)t415) + 384));
                        void * t417 = GM_LD(void *, (((uint8_t *)&F.l6) + 40));
                        uint64_t t418 = GM_LD(uint64_t, ((((uint8_t *)&F.l6) + 40) + 8));
                        uint64_t t419 = gm_l53;
                        if ((uintptr_t)t419 >= (uintptr_t)(t418)) gm_trap_index((uintptr_t)t419, t418, gm_srcrorgjlg51brd, 143, 31);
                        gm_t88rcucg1b7uk t420 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t417) + (uintptr_t)t419 * 56) + 16));
                        void * t421 = F.l0;
                        void * t422 = (void *)(((uint8_t *)t421) + 440);
                        void * t423 = F.l0;
                        void * t424 = GM_LD(void *, (((uint8_t *)t423) + 384));
                        void * t425 = gm_l54;
                        gm_t88rcucg1b7uk t426 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t425));
                        gm_t88rcucg1b7uk t427 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t422, t424, t426);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t428 = (void *)((uint8_t *)&F.l26);
                        gm_b0_1 t429 = gm_f_match_params_6vndkud((void *)NULL, cx, NULL, t416, t420, t427, t428);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t430 = GM_LD(void *, ((uint8_t *)&F.l29));
                        uint64_t t431 = GM_LD(uint64_t, (((uint8_t *)&F.l29) + 8));
                        uint64_t t432 = gm_l53;
                        if ((uintptr_t)t432 >= (uintptr_t)(t431)) gm_trap_index((uintptr_t)t432, t431, gm_srcrorgjlg51brd, 144, 13);
                        void * t433 = gm_l54;
                        GM_ST(void *, (((uint8_t *)t430) + (uintptr_t)t432 * 8), t433);
                        goto gm_lb65;
                    }
gm_lb66:;
                }
gm_lb65:;
                goto gm_lb63;
            }
gm_lb64:;
        }
gm_lb63:;
        gm_trqfvmjtt4sij t434;
        gm_f_list_go2qg0b((void *)&t434, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l55 = t434;
        gm_b16_8 t435 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
        gm_l56 = t435;
        gm_l57 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t437 = gm_l57;
                uint64_t t438 = GM_LD(uint64_t, (((uint8_t *)&gm_l56) + 8));
                uint8_t t439 = (t437 < t438);
                if (!t439) {
                    goto gm_lb67;
                }
                {
                    void * t440 = GM_LD(void *, ((uint8_t *)&gm_l56));
                    uint64_t t441 = GM_LD(uint64_t, (((uint8_t *)&gm_l56) + 8));
                    uint64_t t442 = gm_l57;
                    {
                        {
                            gm_tplpbqf3duvn3 t443 = GM_LD(gm_tplpbqf3duvn3, (((uint8_t *)t440) + (uintptr_t)t442 * 8));
                            gm_l58 = t443;
                            void * t444 = (void *)((uint8_t *)&F.l55);
                            uint32_t t445 = GM_LD(uint32_t, ((uint8_t *)&gm_l58));
                            gm_b0_1 t446 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t444, t445);
                            if (gm_unw.kind) {
                                goto gm_ll436;
                            }
                            goto gm_lb70;
                        }
gm_lb71:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 149, 5);
                    }
gm_lb70:;
                }
gm_lb69:;
                uint64_t t447 = gm_l57;
                uint64_t r448; bool o449 = __builtin_add_overflow(t447, ((uint64_t)1ULL), &r448);
                uint64_t t450 = r448;
                gm_l57 = t450;
            }
        }
        goto gm_ls451;
gm_ll436:;
        if (gm_unw.frame == &F.h && gm_unw.label == 8) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb67; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb69; }
        }
        goto gm_lad;
gm_ls451:;
gm_lb67:;
    }
    {
        gm_l60 = ((uint64_t)0ULL);
        uint64_t t452 = GM_LD(uint64_t, (((uint8_t *)&F.l32) + 8));
        gm_l59 = t452;
        {
            for (;;) {
                {
                    uint64_t t454 = gm_l60;
                    uint64_t t455 = gm_l59;
                    uint8_t t456 = (t454 < t455);
                    if (!t456) {
                        goto gm_lb72;
                    }
                    {
                        {
                            {
                                {
                                    {
                                        uint64_t t457 = gm_l60;
                                        gm_l61 = t457;
                                        void * t458 = GM_LD(void *, ((uint8_t *)&F.l32));
                                        uint64_t t459 = GM_LD(uint64_t, (((uint8_t *)&F.l32) + 8));
                                        uint64_t t460 = gm_l61;
                                        if ((uintptr_t)t460 >= (uintptr_t)(t459)) gm_trap_index((uintptr_t)t460, t459, gm_srcrorgjlg51brd, 151, 14);
                                        uint64_t t461 = GM_LD(uint64_t, (((uint8_t *)t458) + (uintptr_t)t460 * 112));
                                        gm_l62 = t461;
                                        void * t462 = GM_LD(void *, ((uint8_t *)&F.l32));
                                        uint64_t t463 = GM_LD(uint64_t, (((uint8_t *)&F.l32) + 8));
                                        uint64_t t464 = gm_l61;
                                        if ((uintptr_t)t464 >= (uintptr_t)(t463)) gm_trap_index((uintptr_t)t464, t463, gm_srcrorgjlg51brd, 152, 15);
                                        void * t465 = (void *)((((uint8_t *)t462) + (uintptr_t)t464 * 112) + 8);
                                        gm_l63 = t465;
                                        void * t466 = GM_LD(void *, (((uint8_t *)&F.l6) + 40));
                                        uint64_t t467 = GM_LD(uint64_t, ((((uint8_t *)&F.l6) + 40) + 8));
                                        uint64_t t468 = gm_l62;
                                        if ((uintptr_t)t468 >= (uintptr_t)(t467)) gm_trap_index((uintptr_t)t468, t467, gm_srcrorgjlg51brd, 153, 14);
                                        memmove(((uint8_t *)&F.l64), (((uint8_t *)t466) + (uintptr_t)t468 * 56), 56);
                                        {
                                            {
                                                uint8_t t469 = (uint8_t)(((((uint8_t *)&F.l64) + 40))[4] != 0);
                                                if (!t469) {
                                                    goto gm_lb78;
                                                }
                                                uint32_t t470 = GM_LD(uint32_t, (((uint8_t *)&F.l64) + 40));
                                                gm_l65 = t470;
                                                void * t471 = F.l0;
                                                void * t472 = GM_LD(void *, (((uint8_t *)t471) + 384));
                                                uint32_t t473 = gm_l65;
                                                gm_tnnjeerolos0a t474 = gm_f_param_kind_a0aikmb(t472, t473);
                                                gm_l121 = t474;
                                                {
                                                    {
                                                        uint8_t t475 = GM_LD(uint8_t, (((uint8_t *)&gm_l121) + 0));
                                                        uint8_t t476 = (uint8_t)(t475 == ((uint8_t)2ULL));
                                                        if (!t476) {
                                                            goto gm_lb80;
                                                        }
                                                        gm_l120 = ((uint8_t)1);
                                                        goto gm_lb79;
                                                    }
gm_lb80:;
                                                    {
                                                        gm_l120 = ((uint8_t)0);
                                                        goto gm_lb79;
                                                    }
gm_lb81:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 155, 16);
                                                }
gm_lb79:;
                                                uint8_t t477 = gm_l120;
                                                if (t477) {
                                                    void * t478 = F.l0;
                                                    void * t479 = F.l0;
                                                    void * t480 = GM_LD(void *, (((uint8_t *)t479) + 384));
                                                    gm_t88rcucg1b7uk t481 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l64) + 16));
                                                    gm_b16_8 t482 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                                    gm_b16_8 t483 = GM_LD(gm_b16_8, ((uint8_t *)&t482));
                                                    gm_t88rcucg1b7uk t484 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t480, t481, t483);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll453;
                                                    }
                                                    void * t485 = gm_l63;
                                                    gm_tkn42u7na3t81 t486 = gm_f_comptime_arg_vtq6sop((void *)NULL, cx, NULL, t478, t484, t485);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll453;
                                                    }
                                                    gm_l122 = t486;
                                                    uint8_t t487 = (uint8_t)((((uint8_t *)&gm_l122))[4] != 0);
                                                    if (t487) {
                                                        gm_t88rcucg1b7uk t488 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l122));
                                                        gm_l66 = t488;
                                                    } else {
                                                        void * t489 = F.l0;
                                                        void * t490 = GM_LD(void *, (((uint8_t *)t489) + 384));
                                                        gm_tl874t2atnlh3 t491 = gm_l5;
                                                        void * t492 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t490, t491);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll453;
                                                        }
                                                        F.ret = t492;
                                                        goto gm_fret;
                                                    }
                                                    void * t493 = (void *)((uint8_t *)&F.l26);
                                                    uint32_t t494 = gm_l65;
                                                    gm_t88rcucg1b7uk t495 = gm_l66;
                                                    gm_b0_1 t496 = gm_f_set_bind_nsjnlvq((void *)NULL, cx, NULL, t493, t494, t495);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll453;
                                                    }
                                                } else {
                                                    void * t497 = F.l0;
                                                    void * t498 = GM_LD(void *, (((uint8_t *)t497) + 384));
                                                    uint32_t t499 = gm_l65;
                                                    gm_tnnjeerolos0a t500 = gm_f_param_kind_a0aikmb(t498, t499);
                                                    uint8_t t501 = GM_LD(uint8_t, (((uint8_t *)&t500) + 0));
                                                    uint8_t t502 = (uint8_t)((t501 == ((uint8_t)1ULL)));
                                                    gm_tnnjeerolos0a t503;
                                                    GM_ST(uint8_t, (uint8_t *)&t503 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t503 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t503 + 4, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t503 + 0), ((uint8_t)1ULL));
                                                    if (t502) {
                                                        void * t504 = (void *)((uint8_t *)&F.l26);
                                                        uint32_t t505 = gm_l65;
                                                        void * t506 = F.l0;
                                                        void * t507 = GM_LD(void *, (((uint8_t *)t506) + 384));
                                                        void * t508 = F.l0;
                                                        uint64_t t509 = GM_LD(uint64_t, (((uint8_t *)t508) + 392));
                                                        void * t510 = gm_l63;
                                                        gm_t88rcucg1b7uk t511 = gm_f_resolve_effect_arg_4h6q4qv((void *)NULL, cx, NULL, t507, t509, t510);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll453;
                                                        }
                                                        gm_b0_1 t512 = gm_f_set_bind_nsjnlvq((void *)NULL, cx, NULL, t504, t505, t511);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll453;
                                                        }
                                                    } else {
                                                        void * t513 = (void *)((uint8_t *)&F.l26);
                                                        uint32_t t514 = gm_l65;
                                                        void * t515 = F.l0;
                                                        void * t516 = gm_l63;
                                                        gm_t88rcucg1b7uk t517 = gm_f_resolve_ty_uk6c1lp((void *)NULL, cx, NULL, t515, t516);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll453;
                                                        }
                                                        gm_b0_1 t518 = gm_f_set_bind_nsjnlvq((void *)NULL, cx, NULL, t513, t514, t517);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll453;
                                                        }
                                                    }
                                                }
                                                goto gm_lb74;
                                            }
gm_lb78:;
                                        }
gm_lb77:;
                                    }
                                    {
                                        void * t519 = F.l0;
                                        void * t520 = GM_LD(void *, (((uint8_t *)t519) + 384));
                                        gm_t88rcucg1b7uk t521 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l64) + 16));
                                        gm_b16_8 t522 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                        gm_b16_8 t523 = GM_LD(gm_b16_8, ((uint8_t *)&t522));
                                        gm_t88rcucg1b7uk t524 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t520, t521, t523);
                                        if (gm_unw.kind) {
                                            goto gm_ll453;
                                        }
                                        gm_l67 = t524;
                                        void * t525 = gm_l7;
                                        gm_t88rcucg1b7uk t526 = gm_l67;
                                        gm_f_kind_jcnt4hm((void *)&gm_l123, t525, GM_CONV(gm_csguankko4lmhd, t526));
                                        {
                                            {
                                                uint8_t t527 = GM_LD(uint8_t, (((uint8_t *)&gm_l123) + 0));
                                                uint8_t t528 = (uint8_t)(t527 == ((uint8_t)15ULL));
                                                if (!t528) {
                                                    goto gm_lb83;
                                                }
                                                gm_l68 = ((uint8_t)1);
                                                goto gm_lb82;
                                            }
gm_lb83:;
                                            {
                                                uint8_t t529 = GM_LD(uint8_t, (((uint8_t *)&gm_l123) + 0));
                                                uint8_t t530 = (uint8_t)(t529 == ((uint8_t)16ULL));
                                                if (!t530) {
                                                    goto gm_lb84;
                                                }
                                                gm_l68 = ((uint8_t)1);
                                                goto gm_lb82;
                                            }
gm_lb84:;
                                            {
                                                gm_l68 = ((uint8_t)0);
                                                goto gm_lb82;
                                            }
gm_lb85:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 168, 20);
                                        }
gm_lb82:;
                                        F.l69 = ((uint8_t)0);
                                        void * t531 = F.l0;
                                        void * t532 = GM_LD(void *, (((uint8_t *)t531) + 384));
                                        gm_t88rcucg1b7uk t533 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l64) + 16));
                                        gm_closure t534 = ((gm_closure){(void *)gm_f_fn_gnv5vqe, (void *)&F.h, cx});
                                        gm_f_walk_v858co7(t532, GM_CONV(gm_csguankko4lmhd, t533), t534);
                                        if (gm_unw.kind) {
                                            goto gm_ll453;
                                        }
                                        {
                                            {
                                                {
                                                    void * t535 = gm_l7;
                                                    gm_t88rcucg1b7uk t536 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l64) + 16));
                                                    gm_t53at80pfdus3 t537;
                                                    gm_f_kind_jcnt4hm((void *)&t537, t535, GM_CONV(gm_csguankko4lmhd, t536));
                                                    uint8_t t538 = GM_LD(uint8_t, (((uint8_t *)&t537) + 0));
                                                    uint8_t t539 = (uint8_t)(!(t538 == ((uint8_t)6ULL)));
                                                    if (!t539) {
                                                        goto gm_lb87;
                                                    }
                                                }
                                                void * t540 = F.l0;
                                                void * t541 = gm_l63;
                                                uint8_t t542 = gm_f_clearly_value_f7icrt5(t540, t541);
                                                uint8_t t543 = (uint8_t)!t542;
                                                if (!t543) {
                                                    goto gm_lb87;
                                                }
                                                void * t544 = gm_l63;
                                                {
                                                    {
                                                        uint8_t t545 = GM_LD(uint8_t, ((((uint8_t *)t544) + 8) + 0));
                                                        uint8_t t546 = (uint8_t)(t545 == ((uint8_t)10ULL));
                                                        if (!t546) {
                                                            goto gm_lb89;
                                                        }
                                                        gm_l124 = ((uint8_t)0);
                                                        goto gm_lb88;
                                                    }
gm_lb89:;
                                                    {
                                                        gm_l124 = ((uint8_t)1);
                                                        goto gm_lb88;
                                                    }
gm_lb90:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 178, 72);
                                                }
gm_lb88:;
                                                uint8_t t547 = gm_l124;
                                                if (!t547) {
                                                    goto gm_lb87;
                                                }
                                                void * t548 = gm_l63;
                                                {
                                                    {
                                                        uint8_t t549 = GM_LD(uint8_t, ((((uint8_t *)t548) + 8) + 0));
                                                        uint8_t t550 = (uint8_t)(t549 == ((uint8_t)9ULL));
                                                        if (!t550) {
                                                            goto gm_lb92;
                                                        }
                                                        gm_l125 = ((uint8_t)0);
                                                        goto gm_lb91;
                                                    }
gm_lb92:;
                                                    {
                                                        gm_l125 = ((uint8_t)1);
                                                        goto gm_lb91;
                                                    }
gm_lb93:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 178, 100);
                                                }
gm_lb91:;
                                                uint8_t t551 = gm_l125;
                                                if (!t551) {
                                                    goto gm_lb87;
                                                }
                                                void * t552 = F.l0;
                                                void * t553 = gm_l63;
                                                uint8_t t554 = gm_f_denotes_type_jgfet92((void *)NULL, cx, NULL, t552, t553);
                                                if (gm_unw.kind) {
                                                    goto gm_ll453;
                                                }
                                                if (!t554) {
                                                    goto gm_lb87;
                                                }
                                                gm_b16_8 t555 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 40));
                                                gm_b16_8 t556 = GM_LD(gm_b16_8, ((uint8_t *)&t555));
                                                gm_l70 = t556;
                                                gm_l71 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t558 = gm_l71;
                                                        uint64_t t559 = GM_LD(uint64_t, (((uint8_t *)&gm_l70) + 8));
                                                        uint8_t t560 = (t558 < t559);
                                                        if (!t560) {
                                                            goto gm_lb94;
                                                        }
                                                        {
                                                            {
                                                                uint64_t t561 = gm_l71;
                                                                void * t562 = GM_LD(void *, ((uint8_t *)&gm_l70));
                                                                uint64_t t563 = GM_LD(uint64_t, (((uint8_t *)&gm_l70) + 8));
                                                                uint64_t t564 = gm_l71;
                                                                gm_t5v0c8ia6a5mo t565 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t562) + (uintptr_t)t564 * 56));
                                                                GM_ST(uint64_t, ((uint8_t *)&gm_l126 + 0), t561);
                                                                GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l126 + 8), t565);
                                                            }
                                                            {
                                                                {
                                                                    uint64_t t566 = GM_LD(uint64_t, ((uint8_t *)&gm_l126));
                                                                    gm_l72 = t566;
                                                                    memmove(((uint8_t *)&F.l73), (((uint8_t *)&gm_l126) + 8), 56);
                                                                    {
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t567 = (uint8_t)(((((uint8_t *)&F.l73) + 40))[4] != 0);
                                                                                    if (t567) {
                                                                                        goto gm_lb102;
                                                                                    }
                                                                                    gm_l127 = ((uint8_t)0);
                                                                                    goto gm_lb101;
                                                                                }
gm_lb102:;
                                                                                {
                                                                                    gm_l127 = ((uint8_t)1);
                                                                                    goto gm_lb101;
                                                                                }
gm_lb103:;
                                                                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 180, 20);
                                                                            }
gm_lb101:;
                                                                            uint8_t t568 = gm_l127;
                                                                            if (!t568) {
                                                                                goto gm_lb100;
                                                                            }
                                                                            void * t569 = F.l0;
                                                                            void * t570 = GM_LD(void *, (((uint8_t *)t569) + 384));
                                                                            void * t571 = (void *)((uint8_t *)&F.l6);
                                                                            uint64_t t572 = gm_l72;
                                                                            uint8_t t573 = gm_f_inferable_param_f80lrdi(t570, t571, t572);
                                                                            if (!t573) {
                                                                                goto gm_lb100;
                                                                            }
                                                                            gm_b16_8 t574 = GM_LD(gm_b16_8, ((uint8_t *)&F.l73));
                                                                            gm_b16_8 t575 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                                                                            uint8_t t576 = 0;
                                                                            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t575) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t575))) + i * 16, ((uint8_t *)&t574))) { t576 = 1; break; }
                                                                            uint8_t t577 = (uint8_t)(!t576);
                                                                            if (!t577) {
                                                                                goto gm_lb100;
                                                                            }
                                                                            void * t578 = F.l0;
                                                                            void * t579 = gm_l63;
                                                                            gm_tl874t2atnlh3 t580 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t579) + 80));
                                                                            gm_b16_8 t581 = GM_LD(gm_b16_8, ((uint8_t *)&F.l64));
                                                                            gm_b16_8 t582 = GM_LD(gm_b16_8, ((uint8_t *)&F.l73));
                                                                            void * t583 = F.l0;
                                                                            void * t584 = gm_l63;
                                                                            gm_tl874t2atnlh3 t585 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t584) + 80));
                                                                            gm_b16_8 t586 = gm_f_span_text_sv6qv18(t583, GM_CONV(gm_cseahvg8v7p0vs, t585));
                                                                            gm_tfeab279c16rr t587;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t587 + 0), t581);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t587 + 16), t582);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t587 + 32), t586);
                                                                            gm_b16_8 t588 = gm_f_format_s1gurul((void *)NULL, cx, NULL, &t587);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_ll557;
                                                                            }
                                                                            gm_b16_8 t589 = GM_LD(gm_b16_8, ((uint8_t *)&t588));
                                                                            gm_b0_1 t590 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t578, t580, t589);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_ll557;
                                                                            }
                                                                            void * t591 = F.l0;
                                                                            void * t592 = GM_LD(void *, (((uint8_t *)t591) + 384));
                                                                            gm_tl874t2atnlh3 t593 = gm_l5;
                                                                            void * t594 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t592, t593);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_ll557;
                                                                            }
                                                                            F.ret = t594;
                                                                            goto gm_fret;
                                                                        }
gm_lb100:;
                                                                    }
gm_lb99:;
                                                                    goto gm_lb97;
                                                                }
gm_lb98:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 179, 13);
                                                            }
gm_lb97:;
                                                        }
gm_lb96:;
                                                        uint64_t t595 = gm_l71;
                                                        uint64_t r596; bool o597 = __builtin_add_overflow(t595, ((uint64_t)1ULL), &r596);
                                                        uint64_t t598 = r596;
                                                        gm_l71 = t598;
                                                    }
                                                }
                                                goto gm_ls599;
gm_ll557:;
                                                if (gm_unw.frame == &F.h && gm_unw.label == 10) {
                                                    if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb94; }
                                                    if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb96; }
                                                }
                                                goto gm_ll453;
gm_ls599:;
gm_lb94:;
                                                goto gm_lb86;
                                            }
gm_lb87:;
                                        }
gm_lb86:;
                                    }
                                    {
                                        {
                                            {
                                                {
                                                    void * t600 = gm_l63;
                                                    uint8_t t601 = GM_LD(uint8_t, ((((uint8_t *)t600) + 8) + 0));
                                                    uint8_t t602 = (uint8_t)((t601 == ((uint8_t)5ULL)));
                                                    if (!t602) {
                                                        goto gm_lb105;
                                                    }
                                                }
                                                uint8_t t603 = F.l69;
                                                uint8_t t604 = (uint8_t)!t603;
                                                if (!t604) {
                                                    goto gm_lb105;
                                                }
                                                void * t605 = GM_LD(void *, ((uint8_t *)&F.l29));
                                                uint64_t t606 = GM_LD(uint64_t, (((uint8_t *)&F.l29) + 8));
                                                uint64_t t607 = gm_l62;
                                                if ((uintptr_t)t607 >= (uintptr_t)(t606)) gm_trap_index((uintptr_t)t607, t606, gm_srcrorgjlg51brd, 188, 13);
                                                void * t608 = F.l0;
                                                void * t609 = gm_l63;
                                                gm_t88rcucg1b7uk t610 = gm_l67;
                                                void * t611 = gm_f_arg_value_gavegdu((void *)NULL, cx, NULL, t608, t609, t610);
                                                if (gm_unw.kind) {
                                                    goto gm_ll453;
                                                }
                                                GM_ST(void *, (((uint8_t *)t605) + (uintptr_t)t607 * 8), t611);
                                                goto gm_lb74;
                                            }
gm_lb105:;
                                        }
gm_lb104:;
                                        void * t612 = F.l0;
                                        void * t613 = gm_l63;
                                        gm_t88rcucg1b7uk t614 = gm_l67;
                                        gm_f_iterator_arg_r0if28f((void *)&F.l74, (void *)NULL, cx, NULL, t612, t613, t614);
                                        if (gm_unw.kind) {
                                            goto gm_ll453;
                                        }
                                        void * t615 = F.l0;
                                        uint64_t t616 = GM_LD(uint64_t, ((((uint8_t *)t615) + 1280) + 8));
                                        uint8_t t617 = (t616 > ((uint64_t)0ULL));
                                        if (t617) {
                                            {
                                                void * t618 = (void *)((uint8_t *)&F.l47);
                                                uint64_t t619 = gm_l62;
                                                void * t620 = F.l0;
                                                gm_b16_8 t621 = GM_LD(gm_b16_8, (((uint8_t *)t620) + 1280));
                                                gm_tf1bjg81u0glv t622;
                                                GM_ST(uint64_t, ((uint8_t *)&t622 + 0), t619);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t622 + 8), t621);
                                                gm_b0_1 t623 = gm_f_push_14olj4s((void *)NULL, cx, NULL, t618, &t622);
                                                if (gm_unw.kind) {
                                                    goto gm_ll453;
                                                }
                                            }
                                            {
                                                void * t624 = F.l0;
                                                gm_trqfvmjtt4sij t625;
                                                gm_f_list_ir0h3tc_2((void *)&t625, (void *)NULL, cx, NULL);
                                                if (gm_unw.kind) {
                                                    goto gm_ll453;
                                                }
                                                GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t624) + 1280), t625);
                                            }
                                        }
                                        {
                                            {
                                                uint8_t t626 = (uint8_t)((((uint8_t *)&F.l74))[96] != 0);
                                                if (!t626) {
                                                    goto gm_lb107;
                                                }
                                                {
                                                    memmove(((uint8_t *)&F.l75), ((uint8_t *)&F.l74), 96);
                                                }
                                                {
                                                    memmove(((uint8_t *)&F.l76), ((uint8_t *)&F.l75), 96);
                                                }
                                                goto gm_lb106;
                                            }
gm_lb107:;
                                            void * t627 = gm_l63;
                                            memmove(((uint8_t *)&F.l76), ((uint8_t *)t627), 96);
                                        }
gm_lb106:;
                                        void * t628 = F.l0;
                                        void * t629 = F.l0;
                                        void * t630 = GM_LD(void *, (((uint8_t *)t629) + 384));
                                        void * t631 = (void *)((uint8_t *)&F.l76);
                                        gm_t88rcucg1b7uk t632 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l64) + 16));
                                        uint8_t t633 = gm_f_is_const_ref_arg_s0f37he((void *)NULL, cx, NULL, t630, t631, t632);
                                        if (gm_unw.kind) {
                                            goto gm_ll453;
                                        }
                                        GM_ST(uint8_t, (((uint8_t *)t628) + 720), t633);
                                        void * t634 = F.l0;
                                        void * t635 = (void *)((uint8_t *)&F.l76);
                                        uint8_t t636 = F.l69;
                                        uint8_t t637 = (uint8_t)!t636;
                                        if (t637) {
                                            gm_l129 = ((uint8_t)1);
                                        } else {
                                            uint8_t t638 = gm_l68;
                                            gm_l129 = t638;
                                        }
                                        uint8_t t639 = gm_l129;
                                        if (t639) {
                                            gm_t88rcucg1b7uk t640 = gm_l67;
                                            gm_tkn42u7na3t81 t641;
                                            GM_ST(uint8_t, (uint8_t *)&t641 + 5, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t641 + 6, 0);
                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t641), t640);
                                            ((uint8_t *)&t641)[4] = 1;
                                            gm_l128 = t641;
                                        } else {
                                            gm_tkn42u7na3t81 t642;
                                            memset(&t642, 0, sizeof t642);
                                            gm_l128 = t642;
                                        }
                                        gm_tkn42u7na3t81 t643 = gm_l128;
                                        void * t644 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t634, t635, t643);
                                        if (gm_unw.kind) {
                                            goto gm_ll453;
                                        }
                                        gm_l77 = t644;
                                    }
                                    {
                                        void * t645 = F.l0;
                                        GM_ST(uint8_t, (((uint8_t *)t645) + 720), ((uint8_t)0));
                                        {
                                            {
                                                uint8_t t646 = F.l69;
                                                if (!t646) {
                                                    goto gm_lb109;
                                                }
                                                uint8_t t647 = gm_l68;
                                                uint8_t t648 = (uint8_t)!t647;
                                                if (!t648) {
                                                    goto gm_lb109;
                                                }
                                                void * t649 = F.l0;
                                                void * t650 = (void *)((uint8_t *)&F.l76);
                                                void * t651 = gm_l77;
                                                gm_b0_1 t652 = gm_f_no_inference_from_fn_klvrs5n((void *)NULL, cx, NULL, t649, t650, t651);
                                                if (gm_unw.kind) {
                                                    goto gm_ll453;
                                                }
                                                goto gm_lb108;
                                            }
gm_lb109:;
                                        }
gm_lb108:;
                                        {
                                            {
                                                {
                                                    {
                                                        uint8_t t653 = (uint8_t)((((uint8_t *)&F.l74))[96] != 0);
                                                        if (t653) {
                                                            goto gm_lb113;
                                                        }
                                                        gm_l130 = ((uint8_t)1);
                                                        goto gm_lb112;
                                                    }
gm_lb113:;
                                                    {
                                                        gm_l130 = ((uint8_t)0);
                                                        goto gm_lb112;
                                                    }
gm_lb114:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 201, 12);
                                                }
gm_lb112:;
                                                uint8_t t654 = gm_l130;
                                                if (!t654) {
                                                    goto gm_lb111;
                                                }
                                                void * t655 = F.l0;
                                                void * t656 = (void *)((uint8_t *)&F.l76);
                                                void * t657 = gm_l77;
                                                gm_t88rcucg1b7uk t658 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l64) + 16));
                                                uint8_t t659 = gm_f_iterator_call_as_value_00i5mch((void *)NULL, cx, NULL, t655, t656, t657, t658);
                                                if (gm_unw.kind) {
                                                    goto gm_ll453;
                                                }
                                                if (!t659) {
                                                    goto gm_lb111;
                                                }
                                                void * t660 = F.l0;
                                                void * t661 = GM_LD(void *, (((uint8_t *)t660) + 384));
                                                gm_tl874t2atnlh3 t662 = gm_l5;
                                                void * t663 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t661, t662);
                                                if (gm_unw.kind) {
                                                    goto gm_ll453;
                                                }
                                                F.ret = t663;
                                                goto gm_fret;
                                            }
gm_lb111:;
                                        }
gm_lb110:;
                                        void * t664 = F.l0;
                                        void * t665 = gm_l77;
                                        gm_t88rcucg1b7uk t666 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l64) + 16));
                                        void * t667 = gm_f_array_as_slice_gvflfg2((void *)NULL, cx, NULL, t664, t665, t666);
                                        if (gm_unw.kind) {
                                            goto gm_ll453;
                                        }
                                        gm_l77 = t667;
                                        {
                                            {
                                                {
                                                    void * t668 = gm_l7;
                                                    gm_t88rcucg1b7uk t669 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l64) + 16));
                                                    gm_f_kind_jcnt4hm((void *)&gm_l132, t668, GM_CONV(gm_csguankko4lmhd, t669));
                                                }
                                                {
                                                    {
                                                        uint8_t t670 = GM_LD(uint8_t, (((uint8_t *)&gm_l132) + 0));
                                                        uint8_t t671 = (uint8_t)(t670 == ((uint8_t)10ULL));
                                                        if (!t671) {
                                                            goto gm_lb118;
                                                        }
                                                        gm_l131 = ((uint8_t)1);
                                                        goto gm_lb117;
                                                    }
gm_lb118:;
                                                    {
                                                        gm_l131 = ((uint8_t)0);
                                                        goto gm_lb117;
                                                    }
gm_lb119:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 204, 12);
                                                }
gm_lb117:;
                                                uint8_t t672 = gm_l131;
                                                if (!t672) {
                                                    goto gm_lb116;
                                                }
                                                {
                                                    void * t673 = gm_l7;
                                                    void * t674 = F.l0;
                                                    void * t675 = (void *)(((uint8_t *)t674) + 440);
                                                    void * t676 = F.l0;
                                                    void * t677 = GM_LD(void *, (((uint8_t *)t676) + 384));
                                                    void * t678 = gm_l77;
                                                    gm_t88rcucg1b7uk t679 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t678));
                                                    gm_t88rcucg1b7uk t680 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t675, t677, t679);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll453;
                                                    }
                                                    gm_f_kind_jcnt4hm((void *)&gm_l134, t673, GM_CONV(gm_csguankko4lmhd, t680));
                                                }
                                                {
                                                    {
                                                        uint8_t t681 = GM_LD(uint8_t, (((uint8_t *)&gm_l134) + 0));
                                                        uint8_t t682 = (uint8_t)(t681 == ((uint8_t)17ULL));
                                                        if (!t682) {
                                                            goto gm_lb121;
                                                        }
                                                        gm_l133 = ((uint8_t)1);
                                                        goto gm_lb120;
                                                    }
gm_lb121:;
                                                    {
                                                        uint8_t t683 = GM_LD(uint8_t, (((uint8_t *)&gm_l134) + 0));
                                                        uint8_t t684 = (uint8_t)(t683 == ((uint8_t)8ULL));
                                                        if (!t684) {
                                                            goto gm_lb122;
                                                        }
                                                        gm_l133 = ((uint8_t)1);
                                                        goto gm_lb120;
                                                    }
gm_lb122:;
                                                    {
                                                        gm_l133 = ((uint8_t)0);
                                                        goto gm_lb120;
                                                    }
gm_lb123:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 204, 44);
                                                }
gm_lb120:;
                                                uint8_t t685 = gm_l133;
                                                if (!t685) {
                                                    goto gm_lb116;
                                                }
                                                {
                                                    {
                                                        void * t686 = F.l0;
                                                        void * t687 = gm_l77;
                                                        void * t688 = gm_f_using_slice_792h6nm((void *)NULL, cx, NULL, t686, t687);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll453;
                                                        }
                                                        gm_l135 = t688;
                                                        uint8_t t689 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l135)) != 0);
                                                        if (!t689) {
                                                            goto gm_lb125;
                                                        }
                                                        void * t690 = GM_LD(void *, ((uint8_t *)&gm_l135));
                                                        gm_l78 = t690;
                                                        void * t691 = gm_l78;
                                                        gm_l77 = t691;
                                                        goto gm_lb124;
                                                    }
gm_lb125:;
                                                }
gm_lb124:;
                                                goto gm_lb115;
                                            }
gm_lb116:;
                                        }
gm_lb115:;
                                    }
                                    {
                                        F.l79 = ((uint8_t)0);
                                        void * t692 = F.l0;
                                        void * t693 = GM_LD(void *, (((uint8_t *)t692) + 384));
                                        gm_t88rcucg1b7uk t694 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l64) + 16));
                                        gm_closure t695 = ((gm_closure){(void *)gm_f_fn_dbvceo9, (void *)&F.h, cx});
                                        gm_f_walk_v858co7(t693, GM_CONV(gm_csguankko4lmhd, t694), t695);
                                        if (gm_unw.kind) {
                                            goto gm_ll453;
                                        }
                                        {
                                            {
                                                uint64_t t696 = GM_LD(uint64_t, (((uint8_t *)&F.l55) + 8));
                                                uint8_t t697 = (t696 > ((uint64_t)0ULL));
                                                if (!t697) {
                                                    goto gm_lb127;
                                                }
                                                uint8_t t698 = F.l79;
                                                uint8_t t699 = (uint8_t)!t698;
                                                if (!t699) {
                                                    goto gm_lb127;
                                                }
                                                void * t700 = gm_l7;
                                                gm_t88rcucg1b7uk t701 = gm_l67;
                                                uint8_t t702 = gm_f_has_param_u9t0efs(t700, GM_CONV(gm_csguankko4lmhd, t701));
                                                uint8_t t703 = (uint8_t)!t702;
                                                if (!t703) {
                                                    goto gm_lb127;
                                                }
                                                void * t704 = GM_LD(void *, ((uint8_t *)&F.l29));
                                                uint64_t t705 = GM_LD(uint64_t, (((uint8_t *)&F.l29) + 8));
                                                uint64_t t706 = gm_l62;
                                                if ((uintptr_t)t706 >= (uintptr_t)(t705)) gm_trap_index((uintptr_t)t706, t705, gm_srcrorgjlg51brd, 213, 13);
                                                void * t707 = gm_l77;
                                                GM_ST(void *, (((uint8_t *)t704) + (uintptr_t)t706 * 8), t707);
                                                goto gm_lb74;
                                            }
gm_lb127:;
                                        }
gm_lb126:;
                                        void * t708 = F.l0;
                                        void * t709 = (void *)(((uint8_t *)t708) + 440);
                                        void * t710 = F.l0;
                                        void * t711 = GM_LD(void *, (((uint8_t *)t710) + 384));
                                        void * t712 = gm_l77;
                                        gm_t88rcucg1b7uk t713 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t712));
                                        gm_t88rcucg1b7uk t714 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t709, t711, t713);
                                        if (gm_unw.kind) {
                                            goto gm_ll453;
                                        }
                                        gm_l80 = t714;
                                        void * t715 = gm_l7;
                                        gm_t88rcucg1b7uk t716 = gm_l80;
                                        uint8_t t717 = gm_f_has_infer_3o82a0b(t715, GM_CONV(gm_csguankko4lmhd, t716));
                                        if (t717) {
                                            void * t718 = (void *)((uint8_t *)&F.l27);
                                            gm_t88rcucg1b7uk t719 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l64) + 16));
                                            void * t720 = gm_l77;
                                            gm_t88rcucg1b7uk t721 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t720));
                                            void * t722 = gm_l77;
                                            gm_tl874t2atnlh3 t723 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t722) + 72));
                                            gm_thsh8t5u55gps t724;
                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t724 + 0), t719);
                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t724 + 4), t721);
                                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t724 + 8), t723);
                                            gm_b0_1 t725 = gm_f_push_cl1fihl((void *)NULL, cx, NULL, t718, &t724);
                                            if (gm_unw.kind) {
                                                goto gm_ll453;
                                            }
                                        }
                                        gm_trqfvmjtt4sij t726;
                                        gm_f_list_oalq03d((void *)&t726, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_ll453;
                                        }
                                        F.l81 = t726;
                                        void * t727 = F.l0;
                                        void * t728 = GM_LD(void *, (((uint8_t *)t727) + 384));
                                        gm_t88rcucg1b7uk t729 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l64) + 16));
                                        gm_t88rcucg1b7uk t730 = gm_l80;
                                        void * t731 = (void *)((uint8_t *)&F.l81);
                                        gm_b0_1 t732 = gm_f_match_params_6vndkud((void *)NULL, cx, NULL, t728, t729, t730, t731);
                                        if (gm_unw.kind) {
                                            goto gm_ll453;
                                        }
                                        gm_b16_8 t733 = GM_LD(gm_b16_8, ((uint8_t *)&F.l81));
                                        gm_l82 = t733;
                                        gm_l83 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t735 = gm_l83;
                                                uint64_t t736 = GM_LD(uint64_t, (((uint8_t *)&gm_l82) + 8));
                                                uint8_t t737 = (t735 < t736);
                                                if (!t737) {
                                                    goto gm_lb128;
                                                }
                                                {
                                                    void * t738 = GM_LD(void *, ((uint8_t *)&gm_l82));
                                                    uint64_t t739 = GM_LD(uint64_t, (((uint8_t *)&gm_l82) + 8));
                                                    uint64_t t740 = gm_l83;
                                                    {
                                                        {
                                                            gm_tplpbqf3duvn3 t741 = GM_LD(gm_tplpbqf3duvn3, (((uint8_t *)t738) + (uintptr_t)t740 * 8));
                                                            gm_l84 = t741;
                                                            gm_b16_8 t742 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                                            gm_b16_8 t743 = GM_LD(gm_b16_8, ((uint8_t *)&t742));
                                                            uint32_t t744 = GM_LD(uint32_t, ((uint8_t *)&gm_l84));
                                                            gm_tkn42u7na3t81 t745 = gm_f_bound_to_5c11t0h(t743, t744);
                                                            gm_l136 = t745;
                                                            uint8_t t746 = (uint8_t)((((uint8_t *)&gm_l136))[4] != 0);
                                                            if (t746) {
                                                                gm_t88rcucg1b7uk t747 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l136));
                                                                gm_l85 = t747;
                                                            } else {
                                                                void * t748 = (void *)((uint8_t *)&F.l26);
                                                                gm_tplpbqf3duvn3 t749 = gm_l84;
                                                                gm_b0_1 t750 = gm_f_push_h69n5fi((void *)NULL, cx, NULL, t748, t749);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll734;
                                                                }
                                                                goto gm_lb130;
                                                            }
                                                            gm_t88rcucg1b7uk t751 = gm_l85;
                                                            gm_t88rcucg1b7uk t752 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l84) + 4));
                                                            uint8_t t753 = (gm_eq9m6mvtmgde(((uint8_t *)&t751), ((uint8_t *)&t752)));
                                                            if (t753) {
                                                                gm_l138 = ((uint8_t)1);
                                                            } else {
                                                                uint8_t t754 = gm_l21;
                                                                gm_l138 = t754;
                                                            }
                                                            uint8_t t755 = gm_l138;
                                                            if (t755) {
                                                                gm_l137 = ((uint8_t)1);
                                                            } else {
                                                                void * t756 = F.l0;
                                                                void * t757 = GM_LD(void *, (((uint8_t *)t756) + 384));
                                                                gm_t88rcucg1b7uk t758 = gm_l85;
                                                                gm_t88rcucg1b7uk t759 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l84) + 4));
                                                                uint8_t t760 = gm_f_same_int_value_ngrqsok((void *)NULL, cx, NULL, t757, t758, t759);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll734;
                                                                }
                                                                gm_l137 = t760;
                                                            }
                                                            uint8_t t761 = gm_l137;
                                                            if (t761) {
                                                                goto gm_lb130;
                                                            }
                                                            gm_l28 = ((uint8_t)1);
                                                            void * t762 = F.l0;
                                                            void * t763 = gm_l63;
                                                            gm_tl874t2atnlh3 t764 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t763) + 80));
                                                            void * t765 = gm_l7;
                                                            uint32_t t766 = GM_LD(uint32_t, ((uint8_t *)&gm_l84));
                                                            gm_b16_8 t767 = gm_f_param_name_rbnop5l(t765, t766);
                                                            void * t768 = F.l0;
                                                            gm_t88rcucg1b7uk t769 = gm_l85;
                                                            gm_b16_8 t770 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t768, t769);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll734;
                                                            }
                                                            void * t771 = F.l0;
                                                            gm_t88rcucg1b7uk t772 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l84) + 4));
                                                            gm_b16_8 t773 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t771, t772);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll734;
                                                            }
                                                            gm_tfeab279c16rr t774;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t774 + 0), t767);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t774 + 16), t770);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t774 + 32), t773);
                                                            gm_b16_8 t775 = gm_f_format_7u7i1da((void *)NULL, cx, NULL, &t774);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll734;
                                                            }
                                                            gm_b16_8 t776 = GM_LD(gm_b16_8, ((uint8_t *)&t775));
                                                            gm_b0_1 t777 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t762, t764, t776);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll734;
                                                            }
                                                            goto gm_lb131;
                                                        }
gm_lb132:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 220, 9);
                                                    }
gm_lb131:;
                                                }
gm_lb130:;
                                                uint64_t t778 = gm_l83;
                                                uint64_t r779; bool o780 = __builtin_add_overflow(t778, ((uint64_t)1ULL), &r779);
                                                uint64_t t781 = r779;
                                                gm_l83 = t781;
                                            }
                                        }
                                        goto gm_ls782;
gm_ll734:;
                                        if (gm_unw.frame == &F.h && gm_unw.label == 11) {
                                            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb128; }
                                            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb130; }
                                        }
                                        goto gm_ll453;
gm_ls782:;
gm_lb128:;
                                    }
                                    {
                                        void * t783 = GM_LD(void *, ((uint8_t *)&F.l29));
                                        uint64_t t784 = GM_LD(uint64_t, (((uint8_t *)&F.l29) + 8));
                                        uint64_t t785 = gm_l62;
                                        if ((uintptr_t)t785 >= (uintptr_t)(t784)) gm_trap_index((uintptr_t)t785, t784, gm_srcrorgjlg51brd, 229, 9);
                                        void * t786 = gm_l77;
                                        GM_ST(void *, (((uint8_t *)t783) + (uintptr_t)t785 * 8), t786);
                                        goto gm_lb75;
                                    }
                                }
gm_lb76:;
                            }
                            {
                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 150, 5);
                            }
                        }
gm_lb75:;
                    }
gm_lb74:;
                }
                {
                    uint64_t t787 = gm_l60;
                    uint64_t r788; bool o789 = __builtin_add_overflow(t787, ((uint64_t)1ULL), &r788);
                    uint64_t t790 = r788;
                    gm_l60 = t790;
                }
            }
        }
        goto gm_ls791;
gm_ll453:;
        if (gm_unw.frame == &F.h && gm_unw.label == 9) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb72; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb74; }
        }
        goto gm_lad;
gm_ls791:;
gm_lb72:;
    }
    {
        uint8_t t792 = gm_l28;
        if (t792) {
            void * t793 = F.l0;
            void * t794 = GM_LD(void *, (((uint8_t *)t793) + 384));
            gm_tl874t2atnlh3 t795 = gm_l5;
            void * t796 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t794, t795);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t796;
            goto gm_fret;
        }
        void * t797 = F.l0;
        void * t798 = (void *)((uint8_t *)&F.l6);
        void * t799 = (void *)((uint8_t *)&F.l26);
        gm_b16_8 t800 = GM_LD(gm_b16_8, ((uint8_t *)&F.l27));
        gm_b16_8 t801 = GM_LD(gm_b16_8, ((uint8_t *)&t800));
        gm_b0_1 t802 = gm_f_bind_literal_fallbacks_r2021qp((void *)NULL, cx, NULL, t797, t798, t799, t801);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t803 = F.l0;
        void * t804 = (void *)((uint8_t *)&F.l6);
        gm_b16_8 t805 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
        gm_b16_8 t806 = GM_LD(gm_b16_8, ((uint8_t *)&t805));
        void * t807 = (void *)((uint8_t *)&F.l26);
        gm_b0_1 t808 = gm_f_bind_unit_defaults_htn8poj((void *)NULL, cx, NULL, t803, t804, t806, t807);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t809 = F.l0;
        void * t810 = (void *)((uint8_t *)&F.l6);
        void * t811 = (void *)((uint8_t *)&F.l26);
        gm_b0_1 t812 = gm_f_bind_available_effects_uav06po((void *)NULL, cx, NULL, t809, t810, t811);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t813 = F.l0;
        void * t814 = (void *)((uint8_t *)&F.l6);
        gm_b16_8 t815 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
        gm_b16_8 t816 = GM_LD(gm_b16_8, ((uint8_t *)&t815));
        gm_b16_8 t817 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
        gm_b16_8 t818 = GM_LD(gm_b16_8, ((uint8_t *)&t817));
        gm_tl874t2atnlh3 t819 = gm_l5;
        gm_f_generic_type_args_mj9hh1l((void *)&gm_l139, (void *)NULL, cx, NULL, t813, t814, t816, t818, t819);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t820 = (uint8_t)((((uint8_t *)&gm_l139))[16] != 0);
        if (t820) {
            gm_b16_8 t821 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l139));
            gm_l86 = t821;
        } else {
            void * t822 = F.l0;
            void * t823 = GM_LD(void *, (((uint8_t *)t822) + 384));
            gm_tl874t2atnlh3 t824 = gm_l5;
            void * t825 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t823, t824);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t825;
            goto gm_fret;
        }
        void * t826 = F.l0;
        void * t827 = (void *)((uint8_t *)&F.l6);
        gm_b16_8 t828 = gm_l86;
        gm_b16_8 t829 = GM_LD(gm_b16_8, ((uint8_t *)&t828));
        gm_tl874t2atnlh3 t830 = gm_l5;
        uint8_t t831 = gm_f_check_generic_constraint_6138rrh((void *)NULL, cx, NULL, t826, t827, t829, t830);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t832 = (uint8_t)!t831;
        if (t832) {
            void * t833 = F.l0;
            void * t834 = GM_LD(void *, (((uint8_t *)t833) + 384));
            gm_tl874t2atnlh3 t835 = gm_l5;
            void * t836 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t834, t835);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t836;
            goto gm_fret;
        }
        uint8_t t837 = gm_l15;
        if (t837) {
            void * t838 = F.l0;
            void * t839 = F.l0;
            void * t840 = GM_LD(void *, (((uint8_t *)t839) + 384));
            uint32_t t841 = gm_l1;
            gm_b16_8 t842 = gm_l86;
            gm_b16_8 t843 = GM_LD(gm_b16_8, ((uint8_t *)&t842));
            gm_tl874t2atnlh3 t844 = gm_l5;
            uint32_t t845 = gm_f_instantiate_35r5pb2((void *)NULL, cx, NULL, t840, t841, t843, t844);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tl874t2atnlh3 t846 = gm_l5;
            void * t847 = gm_f_fn_ref_aqs2fl4((void *)NULL, cx, NULL, t838, t845, t846);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t847;
            goto gm_fret;
        }
    }
    {
        gm_trqfvmjtt4sij t848;
        gm_f_list_oalq03d((void *)&t848, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l87 = t848;
        gm_b16_8 t849 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 80));
        gm_b16_8 t850 = GM_LD(gm_b16_8, ((uint8_t *)&t849));
        gm_l88 = t850;
        gm_l89 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t852 = gm_l89;
                uint64_t t853 = GM_LD(uint64_t, (((uint8_t *)&gm_l88) + 8));
                uint8_t t854 = (t852 < t853);
                if (!t854) {
                    goto gm_lb133;
                }
                {
                    uint64_t t855 = gm_l89;
                    void * t856 = GM_LD(void *, ((uint8_t *)&gm_l88));
                    uint64_t t857 = GM_LD(uint64_t, (((uint8_t *)&gm_l88) + 8));
                    uint64_t t858 = gm_l89;
                    uint32_t t859 = GM_LD(uint32_t, (((uint8_t *)t856) + (uintptr_t)t858 * 4));
                    gm_tn68el8d14vku t860;
                    GM_ST(uint32_t, (uint8_t *)&t860 + 12, 0);
                    GM_ST(uint64_t, ((uint8_t *)&t860 + 0), t855);
                    GM_ST(uint32_t, ((uint8_t *)&t860 + 8), t859);
                    gm_l140 = t860;
                    {
                        {
                            uint64_t t861 = GM_LD(uint64_t, ((uint8_t *)&gm_l140));
                            gm_l90 = t861;
                            uint32_t t862 = GM_LD(uint32_t, (((uint8_t *)&gm_l140) + 8));
                            gm_l91 = t862;
                            void * t863 = (void *)((uint8_t *)&F.l87);
                            uint32_t t864 = gm_l91;
                            void * t865 = GM_LD(void *, ((uint8_t *)&gm_l86));
                            uint64_t t866 = GM_LD(uint64_t, (((uint8_t *)&gm_l86) + 8));
                            uint64_t t867 = gm_l90;
                            if ((uintptr_t)t867 >= (uintptr_t)(t866)) gm_trap_index((uintptr_t)t867, t866, gm_srcrorgjlg51brd, 239, 72);
                            gm_t88rcucg1b7uk t868 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t865) + (uintptr_t)t867 * 4));
                            gm_tplpbqf3duvn3 t869;
                            GM_ST(uint32_t, ((uint8_t *)&t869 + 0), t864);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t869 + 4), t868);
                            gm_b0_1 t870 = gm_f_push_h69n5fi((void *)NULL, cx, NULL, t863, t869);
                            if (gm_unw.kind) {
                                goto gm_ll851;
                            }
                            goto gm_lb136;
                        }
gm_lb137:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 239, 5);
                    }
gm_lb136:;
                }
gm_lb135:;
                uint64_t t871 = gm_l89;
                uint64_t r872; bool o873 = __builtin_add_overflow(t871, ((uint64_t)1ULL), &r872);
                uint64_t t874 = r872;
                gm_l89 = t874;
            }
        }
        goto gm_ls875;
gm_ll851:;
        if (gm_unw.frame == &F.h && gm_unw.label == 12) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb133; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb135; }
        }
        goto gm_lad;
gm_ls875:;
gm_lb133:;
        gm_trqfvmjtt4sij t876;
        gm_f_list_5dhgg4i((void *)&t876, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l92 = t876;
        {
            {
                uint8_t t877 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
                if (!t877) {
                    goto gm_lb139;
                }
                uint64_t t878 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
                gm_l93 = t878;
                void * t879 = (void *)((uint8_t *)&F.l92);
                uint64_t t880 = gm_l93;
                gm_b0_1 t881 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t879, t880);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb138;
            }
gm_lb139:;
        }
gm_lb138:;
        gm_b16_8 t882 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
        gm_l94 = t882;
        gm_l95 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t884 = gm_l95;
                uint64_t t885 = GM_LD(uint64_t, (((uint8_t *)&gm_l94) + 8));
                uint8_t t886 = (t884 < t885);
                if (!t886) {
                    goto gm_lb140;
                }
                {
                    void * t887 = GM_LD(void *, ((uint8_t *)&gm_l94));
                    uint64_t t888 = GM_LD(uint64_t, (((uint8_t *)&gm_l94) + 8));
                    uint64_t t889 = gm_l95;
                    {
                        {
                            memmove(((uint8_t *)&F.l96), (((uint8_t *)t887) + (uintptr_t)t889 * 112), 112);
                            {
                                {
                                    void * t890 = GM_LD(void *, (((uint8_t *)&F.l6) + 40));
                                    uint64_t t891 = GM_LD(uint64_t, ((((uint8_t *)&F.l6) + 40) + 8));
                                    uint64_t t892 = GM_LD(uint64_t, ((uint8_t *)&F.l96));
                                    if ((uintptr_t)t892 >= (uintptr_t)(t891)) gm_trap_index((uintptr_t)t892, t891, gm_srcrorgjlg51brd, 244, 12);
                                    {
                                        {
                                            uint8_t t893 = (uint8_t)((((((uint8_t *)t890) + (uintptr_t)t892 * 56) + 40))[4] != 0);
                                            if (t893) {
                                                goto gm_lb148;
                                            }
                                            gm_l141 = ((uint8_t)1);
                                            goto gm_lb147;
                                        }
gm_lb148:;
                                        {
                                            gm_l141 = ((uint8_t)0);
                                            goto gm_lb147;
                                        }
gm_lb149:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 244, 12);
                                    }
gm_lb147:;
                                    uint8_t t894 = gm_l141;
                                    if (!t894) {
                                        goto gm_lb146;
                                    }
                                    void * t895 = GM_LD(void *, ((uint8_t *)&F.l29));
                                    uint64_t t896 = GM_LD(uint64_t, (((uint8_t *)&F.l29) + 8));
                                    uint64_t t897 = GM_LD(uint64_t, ((uint8_t *)&F.l96));
                                    if ((uintptr_t)t897 >= (uintptr_t)(t896)) gm_trap_index((uintptr_t)t897, t896, gm_srcrorgjlg51brd, 244, 54);
                                    {
                                        {
                                            uint8_t t898 = (uint8_t)(GM_LD(void *, (((uint8_t *)t895) + (uintptr_t)t897 * 8)) != 0);
                                            if (t898) {
                                                goto gm_lb151;
                                            }
                                            gm_l142 = ((uint8_t)0);
                                            goto gm_lb150;
                                        }
gm_lb151:;
                                        {
                                            gm_l142 = ((uint8_t)1);
                                            goto gm_lb150;
                                        }
gm_lb152:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 244, 54);
                                    }
gm_lb150:;
                                    uint8_t t899 = gm_l142;
                                    if (!t899) {
                                        goto gm_lb146;
                                    }
                                    void * t900 = (void *)((uint8_t *)&F.l92);
                                    uint64_t t901 = GM_LD(uint64_t, ((uint8_t *)&F.l96));
                                    gm_b0_1 t902 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t900, t901);
                                    if (gm_unw.kind) {
                                        goto gm_ll883;
                                    }
                                    goto gm_lb145;
                                }
gm_lb146:;
                            }
gm_lb145:;
                            goto gm_lb143;
                        }
gm_lb144:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 243, 5);
                    }
gm_lb143:;
                }
gm_lb142:;
                uint64_t t903 = gm_l95;
                uint64_t r904; bool o905 = __builtin_add_overflow(t903, ((uint64_t)1ULL), &r904);
                uint64_t t906 = r904;
                gm_l95 = t906;
            }
        }
        goto gm_ls907;
gm_ll883:;
        if (gm_unw.frame == &F.h && gm_unw.label == 13) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb140; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb142; }
        }
        goto gm_lad;
gm_ls907:;
gm_lb140:;
    }
    {
        void * t908 = F.l0;
        void * t909 = (void *)((uint8_t *)&F.l6);
        gm_b16_8 t910 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
        gm_b16_8 t911 = GM_LD(gm_b16_8, ((uint8_t *)&t910));
        gm_b16_8 t912 = GM_LD(gm_b16_8, ((uint8_t *)&F.l87));
        gm_b16_8 t913 = GM_LD(gm_b16_8, ((uint8_t *)&t912));
        gm_tl874t2atnlh3 t914 = gm_l5;
        gm_td7pkamr64l0c t915;
        gm_f_coerce_generic_args_9ald24q((void *)&t915, (void *)NULL, cx, NULL, t908, t909, t911, t913, t914);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l97 = t915;
        void * t916 = (void *)((uint8_t *)&F.l97);
        gm_l98 = t916;
        memmove(((uint8_t *)&F.l99), (((uint8_t *)&F.l97) + 40), 40);
        void * t917 = F.l0;
        void * t918 = GM_LD(void *, (((uint8_t *)t917) + 384));
        void * t919 = (void *)(((uint8_t *)&F.l6) + 64);
        gm_b16_8 t920 = GM_LD(gm_b16_8, ((uint8_t *)&F.l87));
        gm_b16_8 t921 = GM_LD(gm_b16_8, ((uint8_t *)&t920));
        gm_tnpifv20irnph t922 = gm_f_subst_effects_jnlbu5m((void *)NULL, cx, NULL, t918, t919, t921);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l100 = t922;
        void * t923 = F.l0;
        void * t924 = (void *)((uint8_t *)&gm_l100);
        gm_tl874t2atnlh3 t925 = gm_l5;
        gm_b0_1 t926 = gm_f_record_effects_0eel5vu((void *)NULL, cx, NULL, t923, t924, t925);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t927 = F.l0;
        void * t928 = gm_l98;
        gm_b16_8 t929 = GM_LD(gm_b16_8, ((uint8_t *)&F.l99));
        gm_b16_8 t930 = GM_LD(gm_b16_8, ((uint8_t *)&t929));
        gm_b16_8 t931 = GM_LD(gm_b16_8, ((uint8_t *)&F.l92));
        void * t932 = (void *)((uint8_t *)&F.l47);
        gm_b16_8 t933 = GM_LD(gm_b16_8, ((uint8_t *)&F.l43));
        gm_b16_8 t934 = GM_LD(gm_b16_8, ((uint8_t *)&t933));
        gm_b16_8 t935 = gm_f_order_generic_args_m8gcs0c((void *)NULL, cx, NULL, t927, t928, t930, t931, t932, t934);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l101 = t935;
        void * t936 = F.l0;
        void * t937 = GM_LD(void *, (((uint8_t *)t936) + 384));
        uint32_t t938 = gm_l1;
        gm_b16_8 t939 = gm_l86;
        gm_b16_8 t940 = GM_LD(gm_b16_8, ((uint8_t *)&t939));
        gm_tl874t2atnlh3 t941 = gm_l5;
        uint32_t t942 = gm_f_instantiate_35r5pb2((void *)NULL, cx, NULL, t937, t938, t940, t941);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l102 = t942;
        void * t943 = F.l0;
        void * t944 = GM_LD(void *, (((uint8_t *)t943) + 384));
        gm_t88rcucg1b7uk t945 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l6) + 56));
        gm_b16_8 t946 = GM_LD(gm_b16_8, ((uint8_t *)&F.l87));
        gm_b16_8 t947 = GM_LD(gm_b16_8, ((uint8_t *)&t946));
        gm_t88rcucg1b7uk t948 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t944, t945, t947);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t949 = gm_l102;
        void * t950 = gm_l98;
        gm_b16_8 t951 = GM_LD(gm_b16_8, ((uint8_t *)t950));
        gm_tsth9qu1dv0g3 t952;
        memset(&t952, 0, sizeof t952);
        GM_ST(uint8_t, ((uint8_t *)&t952 + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t952 + 8), t949);
        gm_to76jli3bqddq t953;
        GM_ST(gm_tsth9qu1dv0g3, ((uint8_t *)&t953 + 0), t952);
        GM_ST(gm_b16_8, ((uint8_t *)&t953 + 40), t951);
        gm_tl874t2atnlh3 t954 = gm_l5;
        gm_tmun1frmr8p8u t955;
        GM_ST(uint8_t, (uint8_t *)&t955 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t955 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t955 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t955 + 0), ((uint8_t)33ULL));
        GM_ST(gm_to76jli3bqddq, ((uint8_t *)&t955 + 8), t953);
        void * t956 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t948, &t955, t954);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l103 = t956;
        void * t957 = F.l0;
        gm_b16_8 t958 = gm_l101;
        void * t959 = gm_l103;
        void * t960 = gm_f_finish_call_kjknkfg((void *)NULL, cx, NULL, t957, t958, t959, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t960;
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
__attribute__((aligned(4))) void * gm_f_generic_fn_from_expected_ok2k7go(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_generic_fn_from_expected_ok2k7go F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* f */
    gm_tkn42u7na3t81 gm_l2; /* expect */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_t88rcucg1b7uk gm_l4; /* e */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* i */
    gm_t88rcucg1b7uk gm_l15; /* t */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint32_t gm_l19; /* pid */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* k */
    uint32_t gm_l23; /* pid */
    gm_t88rcucg1b7uk gm_l24; /* t */
    gm_t88rcucg1b7uk gm_l25; /* part */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l28; /* c */
    GM_STACK_CHECK(&F, 1712u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l29;
    gm_t53at80pfdus3 gm_l30;
    uint8_t gm_l31;
    gm_tlcm4lvu3g1a8 gm_l32;
    uint8_t gm_l33;
    gm_tnnjeerolos0a gm_l34;
    gm_t88rcucg1b7uk gm_l35;
    gm_tkn42u7na3t81 gm_l36;
    gm_tn68el8d14vku gm_l37;
    gm_tkn42u7na3t81 gm_l38;
    {
        uint8_t t37 = (uint8_t)((((uint8_t *)&gm_l2))[4] != 0);
        if (t37) {
            gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l2));
            gm_l4 = t38;
        } else {
            F.ret = ((void *)0);
            goto gm_fret;
        }
        {
            {
                {
                    {
                        void * t39 = gm_l0;
                        void * t40 = GM_LD(void *, (((uint8_t *)t39) + 384));
                        void * t41 = (void *)(((uint8_t *)t40) + 8);
                        void * t42 = gm_l0;
                        void * t43 = (void *)(((uint8_t *)t42) + 440);
                        void * t44 = gm_l0;
                        void * t45 = GM_LD(void *, (((uint8_t *)t44) + 384));
                        gm_t88rcucg1b7uk t46 = gm_l4;
                        gm_t88rcucg1b7uk t47 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t43, t45, t46);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_kind_jcnt4hm((void *)&gm_l30, t41, GM_CONV(gm_csguankko4lmhd, t47));
                        uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                        uint8_t t49 = (uint8_t)(t48 == ((uint8_t)16ULL));
                        if (!t49) {
                            goto gm_lb2;
                        }
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l30) + 8), 48);
                        void * t50 = gm_l0;
                        void * t51 = GM_LD(void *, (((uint8_t *)t50) + 384));
                        void * t52 = GM_LD(void *, (((uint8_t *)t51) + 344));
                        uint64_t t53 = GM_LD(uint64_t, ((((uint8_t *)t51) + 344) + 8));
                        uint32_t t54 = gm_l1;
                        if ((uintptr_t)t54 >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)t54, t53, gm_srcrorgjlg51brd, 687, 12);
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)t52) + (uintptr_t)t54 * 200), 200);
                        gm_trqfvmjtt4sij t55;
                        gm_f_list_nof7vfj((void *)&t55, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l7 = t55;
                        gm_b16_8 t56 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 40));
                        gm_l8 = t56;
                        gm_l9 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t57 = gm_l9;
                                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint8_t t59 = (t57 < t58);
                                if (!t59) {
                                    goto gm_lb3;
                                }
                                {
                                    void * t60 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t62 = gm_l9;
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l10), (((uint8_t *)t60) + (uintptr_t)t62 * 56), 56);
                                            {
                                                {
                                                    uint8_t t63 = (uint8_t)(((((uint8_t *)&F.l10) + 40))[4] != 0);
                                                    if (t63) {
                                                        goto gm_lb9;
                                                    }
                                                    gm_l31 = ((uint8_t)1);
                                                    goto gm_lb8;
                                                }
gm_lb9:;
                                                {
                                                    gm_l31 = ((uint8_t)0);
                                                    goto gm_lb8;
                                                }
gm_lb10:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 690, 12);
                                            }
gm_lb8:;
                                            uint8_t t64 = gm_l31;
                                            if (t64) {
                                                void * t65 = (void *)((uint8_t *)&F.l7);
                                                gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 16));
                                                gm_b0_1 t67 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t65, t66);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb6;
                                        }
gm_lb7:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 689, 5);
                                    }
gm_lb6:;
                                }
gm_lb5:;
                                uint64_t t68 = gm_l9;
                                uint64_t r69; bool o70 = __builtin_add_overflow(t68, ((uint64_t)1ULL), &r69);
                                uint64_t t71 = r69;
                                gm_l9 = t71;
                            }
                        }
gm_lb3:;
                        uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
                        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                        uint8_t t74 = (!(t72 == t73));
                        if (t74) {
                            F.ret = ((void *)0);
                            goto gm_fret;
                        }
                    }
                    {
                        gm_trqfvmjtt4sij t75;
                        gm_f_list_oalq03d((void *)&t75, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l11 = t75;
                        gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                        gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&t76));
                        gm_l12 = t77;
                        gm_l13 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t78 = gm_l13;
                                uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                uint8_t t80 = (t78 < t79);
                                if (!t80) {
                                    goto gm_lb11;
                                }
                                {
                                    uint64_t t81 = gm_l13;
                                    void * t82 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                    uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                    uint64_t t84 = gm_l13;
                                    gm_t88rcucg1b7uk t85 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t82) + (uintptr_t)t84 * 4));
                                    gm_tlcm4lvu3g1a8 t86;
                                    GM_ST(uint32_t, (uint8_t *)&t86 + 12, 0);
                                    GM_ST(uint64_t, ((uint8_t *)&t86 + 0), t81);
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t86 + 8), t85);
                                    gm_l32 = t86;
                                    {
                                        {
                                            uint64_t t87 = GM_LD(uint64_t, ((uint8_t *)&gm_l32));
                                            gm_l14 = t87;
                                            gm_t88rcucg1b7uk t88 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l32) + 8));
                                            gm_l15 = t88;
                                            void * t89 = gm_l0;
                                            void * t90 = GM_LD(void *, (((uint8_t *)t89) + 384));
                                            gm_t88rcucg1b7uk t91 = gm_l15;
                                            void * t92 = GM_LD(void *, ((uint8_t *)&F.l5));
                                            uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                            uint64_t t94 = gm_l14;
                                            if ((uintptr_t)t94 >= (uintptr_t)(t93)) gm_trap_index((uintptr_t)t94, t93, gm_srcrorgjlg51brd, 694, 65);
                                            gm_t88rcucg1b7uk t95 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t92) + (uintptr_t)t94 * 4));
                                            void * t96 = (void *)((uint8_t *)&F.l11);
                                            gm_b0_1 t97 = gm_f_match_params_6vndkud((void *)NULL, cx, NULL, t90, t91, t95, t96);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb14;
                                        }
gm_lb15:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 694, 5);
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                uint64_t t98 = gm_l13;
                                uint64_t r99; bool o100 = __builtin_add_overflow(t98, ((uint64_t)1ULL), &r99);
                                uint64_t t101 = r99;
                                gm_l13 = t101;
                            }
                        }
gm_lb11:;
                        void * t102 = gm_l0;
                        void * t103 = GM_LD(void *, (((uint8_t *)t102) + 384));
                        gm_t88rcucg1b7uk t104 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l6) + 56));
                        gm_t88rcucg1b7uk t105 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l5) + 16));
                        void * t106 = (void *)((uint8_t *)&F.l11);
                        gm_b0_1 t107 = gm_f_match_params_6vndkud((void *)NULL, cx, NULL, t103, t104, t105, t106);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_trqfvmjtt4sij t108;
                        gm_f_list_nof7vfj((void *)&t108, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l16 = t108;
                        gm_b16_8 t109 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 80));
                        gm_l17 = t109;
                        gm_l18 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t110 = gm_l18;
                                uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                uint8_t t112 = (t110 < t111);
                                if (!t112) {
                                    goto gm_lb16;
                                }
                                {
                                    void * t113 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                    uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                    uint64_t t115 = gm_l18;
                                    {
                                        {
                                            uint32_t t116 = GM_LD(uint32_t, (((uint8_t *)t113) + (uintptr_t)t115 * 4));
                                            gm_l19 = t116;
                                            void * t117 = gm_l0;
                                            void * t118 = GM_LD(void *, (((uint8_t *)t117) + 384));
                                            uint32_t t119 = gm_l19;
                                            gm_tnnjeerolos0a t120 = gm_f_param_kind_a0aikmb(t118, t119);
                                            gm_l34 = t120;
                                            {
                                                {
                                                    uint8_t t121 = GM_LD(uint8_t, (((uint8_t *)&gm_l34) + 0));
                                                    uint8_t t122 = (uint8_t)(t121 == ((uint8_t)2ULL));
                                                    if (!t122) {
                                                        goto gm_lb22;
                                                    }
                                                    gm_l33 = ((uint8_t)1);
                                                    goto gm_lb21;
                                                }
gm_lb22:;
                                                {
                                                    gm_l33 = ((uint8_t)0);
                                                    goto gm_lb21;
                                                }
gm_lb23:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 698, 12);
                                            }
gm_lb21:;
                                            uint8_t t123 = gm_l33;
                                            if (t123) {
                                                F.ret = ((void *)0);
                                                goto gm_fret;
                                            }
                                            void * t124 = (void *)((uint8_t *)&F.l16);
                                            gm_b16_8 t125 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                                            gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
                                            uint32_t t127 = gm_l19;
                                            gm_tkn42u7na3t81 t128 = gm_f_bound_to_5c11t0h(t126, t127);
                                            gm_l36 = t128;
                                            uint8_t t129 = (uint8_t)((((uint8_t *)&gm_l36))[4] != 0);
                                            if (t129) {
                                                gm_t88rcucg1b7uk t130 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l36));
                                                gm_l35 = t130;
                                            } else {
                                                F.ret = ((void *)0);
                                                goto gm_fret;
                                            }
                                            gm_t88rcucg1b7uk t131 = gm_l35;
                                            gm_b0_1 t132 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t124, t131);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb19;
                                        }
gm_lb20:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 697, 5);
                                    }
gm_lb19:;
                                }
gm_lb18:;
                                uint64_t t133 = gm_l18;
                                uint64_t r134; bool o135 = __builtin_add_overflow(t133, ((uint64_t)1ULL), &r134);
                                uint64_t t136 = r134;
                                gm_l18 = t136;
                            }
                        }
gm_lb16:;
                    }
                    {
                        gm_b16_8 t137 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 80));
                        gm_b16_8 t138 = GM_LD(gm_b16_8, ((uint8_t *)&t137));
                        gm_l20 = t138;
                        gm_l21 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t139 = gm_l21;
                                uint64_t t140 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                uint8_t t141 = (t139 < t140);
                                if (!t141) {
                                    goto gm_lb24;
                                }
                                {
                                    uint64_t t142 = gm_l21;
                                    void * t143 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                    uint64_t t144 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                    uint64_t t145 = gm_l21;
                                    uint32_t t146 = GM_LD(uint32_t, (((uint8_t *)t143) + (uintptr_t)t145 * 4));
                                    gm_tn68el8d14vku t147;
                                    GM_ST(uint32_t, (uint8_t *)&t147 + 12, 0);
                                    GM_ST(uint64_t, ((uint8_t *)&t147 + 0), t142);
                                    GM_ST(uint32_t, ((uint8_t *)&t147 + 8), t146);
                                    gm_l37 = t147;
                                    {
                                        {
                                            uint64_t t148 = GM_LD(uint64_t, ((uint8_t *)&gm_l37));
                                            gm_l22 = t148;
                                            uint32_t t149 = GM_LD(uint32_t, (((uint8_t *)&gm_l37) + 8));
                                            gm_l23 = t149;
                                            void * t150 = GM_LD(void *, ((uint8_t *)&F.l16));
                                            uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                            uint64_t t152 = gm_l22;
                                            if ((uintptr_t)t152 >= (uintptr_t)(t151)) gm_trap_index((uintptr_t)t152, t151, gm_srcrorgjlg51brd, 702, 14);
                                            gm_t88rcucg1b7uk t153 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t150) + (uintptr_t)t152 * 4));
                                            gm_l24 = t153;
                                            {
                                                {
                                                    void * t154 = gm_l0;
                                                    void * t155 = GM_LD(void *, (((uint8_t *)t154) + 384));
                                                    gm_t88rcucg1b7uk t156 = gm_l24;
                                                    gm_tkn42u7na3t81 t157 = gm_f_second_class_part_k6i54mk(t155, GM_CONV(gm_csguankko4lmhd, t156));
                                                    gm_l38 = t157;
                                                    uint8_t t158 = (uint8_t)((((uint8_t *)&gm_l38))[4] != 0);
                                                    if (!t158) {
                                                        goto gm_lb30;
                                                    }
                                                    gm_t88rcucg1b7uk t159 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l38));
                                                    gm_l25 = t159;
                                                    void * t160 = gm_l0;
                                                    gm_tl874t2atnlh3 t161 = gm_l3;
                                                    void * t162 = gm_l0;
                                                    void * t163 = GM_LD(void *, (((uint8_t *)t162) + 384));
                                                    gm_t88rcucg1b7uk t164 = gm_l24;
                                                    gm_t88rcucg1b7uk t165 = gm_l25;
                                                    gm_b16_8 t166 = gm_f_not_first_class_dve75oi((void *)NULL, cx, NULL, t163, t164, t165);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t167 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t160, t161, t166);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb29;
                                                }
gm_lb30:;
                                            }
gm_lb29:;
                                            void * t168 = gm_l0;
                                            void * t169 = GM_LD(void *, (((uint8_t *)t168) + 384));
                                            uint32_t t170 = gm_l23;
                                            gm_b16_8 t171 = gm_f_param_constraints_2k5fnnl(t169, t170);
                                            gm_l26 = t171;
                                            gm_l27 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t172 = gm_l27;
                                                    uint64_t t173 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                                    uint8_t t174 = (t172 < t173);
                                                    if (!t174) {
                                                        goto gm_lb31;
                                                    }
                                                    {
                                                        void * t175 = GM_LD(void *, ((uint8_t *)&gm_l26));
                                                        uint64_t t176 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                                        uint64_t t177 = gm_l27;
                                                        {
                                                            {
                                                                gm_t9qkh0rsooc8d t178 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t175) + (uintptr_t)t177 * 1));
                                                                gm_l28 = t178;
                                                                void * t179 = gm_l0;
                                                                void * t180 = GM_LD(void *, (((uint8_t *)t179) + 384));
                                                                gm_t88rcucg1b7uk t181 = gm_l24;
                                                                gm_t9qkh0rsooc8d t182 = gm_l28;
                                                                uint8_t t183 = gm_f_satisfies_p0n2er8((void *)NULL, cx, NULL, t180, t181, t182);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                uint8_t t184 = (uint8_t)!t183;
                                                                if (t184) {
                                                                    void * t185 = gm_l0;
                                                                    gm_tl874t2atnlh3 t186 = gm_l3;
                                                                    void * t187 = gm_l0;
                                                                    gm_t88rcucg1b7uk t188 = gm_l24;
                                                                    gm_b16_8 t189 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t187, t188);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_t9qkh0rsooc8d t190 = gm_l28;
                                                                    gm_b16_8 t191 = gm_f_constraint_name_ombut3o(t190);
                                                                    void * t192 = gm_l0;
                                                                    void * t193 = GM_LD(void *, (((uint8_t *)t192) + 384));
                                                                    void * t194 = (void *)(((uint8_t *)t193) + 8);
                                                                    uint32_t t195 = gm_l23;
                                                                    gm_b16_8 t196 = gm_f_param_name_rbnop5l(t194, t195);
                                                                    gm_tfeab279c16rr t197;
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t197 + 0), t189);
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t197 + 16), t191);
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t197 + 32), t196);
                                                                    gm_b16_8 t198 = gm_f_format_d2d7bae((void *)NULL, cx, NULL, &t197);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_b16_8 t199 = GM_LD(gm_b16_8, ((uint8_t *)&t198));
                                                                    gm_b0_1 t200 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t185, t186, t199);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                goto gm_lb34;
                                                            }
gm_lb35:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 704, 9);
                                                        }
gm_lb34:;
                                                    }
gm_lb33:;
                                                    uint64_t t201 = gm_l27;
                                                    uint64_t r202; bool o203 = __builtin_add_overflow(t201, ((uint64_t)1ULL), &r202);
                                                    uint64_t t204 = r202;
                                                    gm_l27 = t204;
                                                }
                                            }
gm_lb31:;
                                            goto gm_lb27;
                                        }
gm_lb28:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 701, 5);
                                    }
gm_lb27:;
                                }
gm_lb26:;
                                uint64_t t205 = gm_l21;
                                uint64_t r206; bool o207 = __builtin_add_overflow(t205, ((uint64_t)1ULL), &r206);
                                uint64_t t208 = r206;
                                gm_l21 = t208;
                            }
                        }
gm_lb24:;
                    }
                    {
                        void * t209 = gm_l0;
                        void * t210 = gm_l0;
                        void * t211 = GM_LD(void *, (((uint8_t *)t210) + 384));
                        uint32_t t212 = gm_l1;
                        gm_b16_8 t213 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                        gm_b16_8 t214 = GM_LD(gm_b16_8, ((uint8_t *)&t213));
                        gm_tl874t2atnlh3 t215 = gm_l3;
                        uint32_t t216 = gm_f_instantiate_35r5pb2((void *)NULL, cx, NULL, t211, t212, t214, t215);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tl874t2atnlh3 t217 = gm_l3;
                        void * t218 = gm_f_fn_ref_aqs2fl4((void *)NULL, cx, NULL, t209, t216, t217);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t218;
                        goto gm_fret;
                        gm_l29 = ((void *)0);
                        goto gm_lb1;
                    }
                }
gm_lb2:;
            }
            {
                F.ret = ((void *)0);
                goto gm_fret;
                gm_l29 = ((void *)0);
            }
        }
gm_lb1:;
    }
    {
        void * t219 = gm_l29;
        F.ret = t219;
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
__attribute__((aligned(4))) void gm_f_generic_type_args_mj9hh1l(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_generic_type_args_mj9hh1l F;
    void * gm_l0; /* cx */
    void * gm_l1; /* sig */
    gm_b16_8 gm_l2; /* binds */
    gm_b16_8 gm_l3; /* values */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    uint8_t gm_l6; /* failed_arg */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    void * gm_l9; /* v */
    void * gm_l10; /* x */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint32_t gm_l14; /* pid */
    gm_t88rcucg1b7uk gm_l15; /* vty */
    gm_t88rcucg1b7uk gm_l16; /* t */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    void * gm_l20; /* d */
    gm_t88rcucg1b7uk gm_l21; /* t */
    GM_STACK_CHECK(&F, 1192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l22;
    gm_tkn42u7na3t81 gm_l23;
    gm_tnnjeerolos0a gm_l24;
    gm_tkn42u7na3t81 gm_l25;
    gm_t88rcucg1b7uk gm_l26;
    gm_tkn42u7na3t81 gm_l27;
    gm_t88rcucg1b7uk gm_l28;
    gm_tkn42u7na3t81 gm_l29;
    gm_tkn42u7na3t81 gm_l30;
    void * t28 = gm_l0;
    void * t29 = GM_LD(void *, (((uint8_t *)t28) + 384));
    void * t30 = (void *)(((uint8_t *)t29) + 8);
    gm_l5 = t30;
    gm_l6 = ((uint8_t)0);
    gm_b16_8 t31 = gm_l3;
    gm_l7 = t31;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t32 = gm_l8;
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t34 = (t32 < t33);
            if (!t34) {
                goto gm_lb1;
            }
            {
                void * t35 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t37 = gm_l8;
                {
                    {
                        void * t38 = GM_LD(void *, (((uint8_t *)t35) + (uintptr_t)t37 * 8));
                        gm_l9 = t38;
                        uint8_t t39 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l9)) != 0);
                        if (t39) {
                            void * t40 = GM_LD(void *, ((uint8_t *)&gm_l9));
                            gm_l10 = t40;
                        } else {
                            goto gm_lb3;
                        }
                        void * t41 = gm_l5;
                        void * t42 = gm_l0;
                        void * t43 = (void *)(((uint8_t *)t42) + 440);
                        void * t44 = gm_l0;
                        void * t45 = GM_LD(void *, (((uint8_t *)t44) + 384));
                        void * t46 = gm_l10;
                        gm_t88rcucg1b7uk t47 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t46));
                        gm_t88rcucg1b7uk t48 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t43, t45, t47);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t49 = gm_f_mentions_error_37knu7r(t41, GM_CONV(gm_csguankko4lmhd, t48));
                        if (t49) {
                            gm_l6 = ((uint8_t)1);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 358, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t50 = gm_l8;
            uint64_t r51; bool o52 = __builtin_add_overflow(t50, ((uint64_t)1ULL), &r51);
            uint64_t t53 = r51;
            gm_l8 = t53;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t54;
        gm_f_list_nof7vfj((void *)&t54, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t54;
    }
    void * t55 = gm_l1;
    gm_b16_8 t56 = GM_LD(gm_b16_8, (((uint8_t *)t55) + 80));
    gm_l12 = t56;
    gm_l13 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t57 = gm_l13;
            uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
            uint8_t t59 = (t57 < t58);
            if (!t59) {
                goto gm_lb6;
            }
            {
                void * t60 = GM_LD(void *, ((uint8_t *)&gm_l12));
                uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint64_t t62 = gm_l13;
                {
                    {
                        uint32_t t63 = GM_LD(uint32_t, (((uint8_t *)t60) + (uintptr_t)t62 * 4));
                        gm_l14 = t63;
                        {
                            {
                                uint8_t t64 = gm_l6;
                                if (!t64) {
                                    goto gm_lb12;
                                }
                                gm_b16_8 t65 = gm_l2;
                                uint32_t t66 = gm_l14;
                                gm_tkn42u7na3t81 t67 = gm_f_bound_to_5c11t0h(t65, t66);
                                gm_l23 = t67;
                                {
                                    {
                                        uint8_t t68 = (uint8_t)((((uint8_t *)&gm_l23))[4] != 0);
                                        if (t68) {
                                            goto gm_lb14;
                                        }
                                        gm_l22 = ((uint8_t)1);
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                    {
                                        gm_l22 = ((uint8_t)0);
                                        goto gm_lb13;
                                    }
gm_lb15:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 364, 27);
                                }
gm_lb13:;
                                uint8_t t69 = gm_l22;
                                if (!t69) {
                                    goto gm_lb12;
                                }
                                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                goto gm_fdone;
                            }
gm_lb12:;
                        }
gm_lb11:;
                        {
                            {
                                void * t70 = gm_l0;
                                void * t71 = GM_LD(void *, (((uint8_t *)t70) + 384));
                                uint32_t t72 = gm_l14;
                                gm_tnnjeerolos0a t73 = gm_f_param_kind_a0aikmb(t71, t72);
                                gm_l24 = t73;
                                uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                                uint8_t t75 = (uint8_t)(t74 == ((uint8_t)2ULL));
                                if (!t75) {
                                    goto gm_lb17;
                                }
                                gm_t88rcucg1b7uk t76 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l24) + 4));
                                gm_l15 = t76;
                                {
                                    {
                                        gm_b16_8 t77 = gm_l2;
                                        uint32_t t78 = gm_l14;
                                        gm_tkn42u7na3t81 t79 = gm_f_bound_to_5c11t0h(t77, t78);
                                        gm_l25 = t79;
                                        uint8_t t80 = (uint8_t)((((uint8_t *)&gm_l25))[4] != 0);
                                        if (!t80) {
                                            goto gm_lb19;
                                        }
                                        gm_t88rcucg1b7uk t81 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l25));
                                        gm_l16 = t81;
                                        void * t82 = (void *)((uint8_t *)&F.l11);
                                        void * t83 = gm_l0;
                                        gm_t88rcucg1b7uk t84 = gm_l16;
                                        gm_t88rcucg1b7uk t85 = gm_l15;
                                        void * t86 = gm_l5;
                                        uint32_t t87 = gm_l14;
                                        gm_b16_8 t88 = gm_f_param_name_rbnop5l(t86, t87);
                                        gm_tl874t2atnlh3 t89 = gm_l4;
                                        gm_tkn42u7na3t81 t90 = gm_f_normalize_value_fgo7ofj((void *)NULL, cx, NULL, t83, t84, t85, t88, t89);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l27 = t90;
                                        uint8_t t91 = (uint8_t)((((uint8_t *)&gm_l27))[4] != 0);
                                        if (t91) {
                                            gm_t88rcucg1b7uk t92 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l27));
                                            gm_l26 = t92;
                                        } else {
                                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                            goto gm_fdone;
                                        }
                                        gm_t88rcucg1b7uk t93 = gm_l26;
                                        gm_b0_1 t94 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t82, t93);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb19:;
                                }
gm_lb18:;
                                void * t95 = gm_l1;
                                gm_b16_8 t96 = GM_LD(gm_b16_8, (((uint8_t *)t95) + 40));
                                gm_l17 = t96;
                                gm_l18 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t97 = gm_l18;
                                        uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                        uint8_t t99 = (t97 < t98);
                                        if (!t99) {
                                            goto gm_lb20;
                                        }
                                        {
                                            void * t100 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                            uint64_t t101 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                            uint64_t t102 = gm_l18;
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l19), (((uint8_t *)t100) + (uintptr_t)t102 * 56), 56);
                                                    gm_t9805qtonbsag t103 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)&F.l19) + 40));
                                                    uint32_t t104 = gm_l14;
                                                    gm_t9805qtonbsag t105;
                                                    GM_ST(uint8_t, (uint8_t *)&t105 + 5, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t105 + 6, 0);
                                                    GM_ST(uint32_t, ((uint8_t *)&t105), t104);
                                                    ((uint8_t *)&t105)[4] = 1;
                                                    uint8_t t106 = (!gm_eqkricceou4u(((uint8_t *)&t103), ((uint8_t *)&t105)));
                                                    if (t106) {
                                                        goto gm_lb22;
                                                    }
                                                    uint8_t t107 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l19) + 32)) != 0);
                                                    if (t107) {
                                                        void * t108 = GM_LD(void *, (((uint8_t *)&F.l19) + 32));
                                                        gm_l20 = t108;
                                                    } else {
                                                        void * t109 = gm_l0;
                                                        gm_tl874t2atnlh3 t110 = gm_l4;
                                                        gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
                                                        gm_tnpifv20irnph t112;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t112 + 0), t111);
                                                        gm_b16_8 t113 = gm_f_format_qv493su((void *)NULL, cx, NULL, t112);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)&t113));
                                                        gm_b0_1 t115 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t109, t110, t114);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                                        goto gm_fdone;
                                                    }
                                                    void * t116 = (void *)((uint8_t *)&F.l11);
                                                    void * t117 = gm_l0;
                                                    gm_t88rcucg1b7uk t118 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l19) + 16));
                                                    void * t119 = gm_l20;
                                                    gm_tkn42u7na3t81 t120 = gm_f_comptime_arg_vtq6sop((void *)NULL, cx, NULL, t117, t118, t119);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l29 = t120;
                                                    uint8_t t121 = (uint8_t)((((uint8_t *)&gm_l29))[4] != 0);
                                                    if (t121) {
                                                        gm_t88rcucg1b7uk t122 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l29));
                                                        gm_l28 = t122;
                                                    } else {
                                                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                                        goto gm_fdone;
                                                    }
                                                    gm_t88rcucg1b7uk t123 = gm_l28;
                                                    gm_b0_1 t124 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t116, t123);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb20;
                                                }
gm_lb24:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 370, 13);
                                            }
gm_lb23:;
                                        }
gm_lb22:;
                                        uint64_t t125 = gm_l18;
                                        uint64_t r126; bool o127 = __builtin_add_overflow(t125, ((uint64_t)1ULL), &r126);
                                        uint64_t t128 = r126;
                                        gm_l18 = t128;
                                    }
                                }
gm_lb20:;
                                goto gm_lb8;
                            }
gm_lb17:;
                        }
gm_lb16:;
                        {
                            {
                                gm_b16_8 t129 = gm_l2;
                                uint32_t t130 = gm_l14;
                                gm_tkn42u7na3t81 t131 = gm_f_bound_to_5c11t0h(t129, t130);
                                gm_l30 = t131;
                                uint8_t t132 = (uint8_t)((((uint8_t *)&gm_l30))[4] != 0);
                                if (!t132) {
                                    goto gm_lb26;
                                }
                                gm_t88rcucg1b7uk t133 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l30));
                                gm_l21 = t133;
                                void * t134 = (void *)((uint8_t *)&F.l11);
                                gm_t88rcucg1b7uk t135 = gm_l21;
                                gm_b0_1 t136 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t134, t135);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb8;
                            }
gm_lb26:;
                        }
gm_lb25:;
                        void * t137 = gm_l0;
                        void * t138 = GM_LD(void *, (((uint8_t *)t137) + 384));
                        uint32_t t139 = gm_l14;
                        gm_tnnjeerolos0a t140 = gm_f_param_kind_a0aikmb(t138, t139);
                        uint8_t t141 = GM_LD(uint8_t, (((uint8_t *)&t140) + 0));
                        uint8_t t142 = (uint8_t)((t141 == ((uint8_t)1ULL)));
                        gm_tnnjeerolos0a t143;
                        GM_ST(uint8_t, (uint8_t *)&t143 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t143 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t143 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)1ULL));
                        if (t142) {
                            void * t144 = (void *)((uint8_t *)&F.l11);
                            void * t145 = gm_l5;
                            gm_tnpifv20irnph t146 = gm_f_empty_effects_r0iv3pv();
                            gm_t53at80pfdus3 t147;
                            memset(&t147, 0, sizeof t147);
                            GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)24ULL));
                            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t147 + 8), t146);
                            gm_t88rcucg1b7uk t148 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t145, &t147);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t149 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t144, t148);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb8;
                        }
                        void * t150 = gm_l0;
                        void * t151 = gm_l1;
                        uint32_t t152 = gm_l14;
                        gm_b16_8 t153 = gm_l3;
                        gm_tl874t2atnlh3 t154 = gm_l4;
                        gm_b0_1 t155 = gm_f_report_cannot_infer_tor1q4u((void *)NULL, cx, NULL, t150, t151, t152, t153, t154);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                        goto gm_fdone;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 363, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t156 = gm_l13;
            uint64_t r157; bool o158 = __builtin_add_overflow(t156, ((uint64_t)1ULL), &r157);
            uint64_t t159 = r157;
            gm_l13 = t159;
        }
    }
gm_lb6:;
    {
        gm_b16_8 t160 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t160);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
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
inline __attribute__((aligned(4))) uint8_t gm_f_given_by_name_pd5ma4t(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_given_by_name_pd5ma4t F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    gm_t08olq97rscn3 gm_l4; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 182u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_is_instantiation_vgsqc8f *)((&F.h)->up))->l2));
    gm_l1 = t9;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l2;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t15 = gm_l2;
                {
                    {
                        memmove(((uint8_t *)&F.l3), (((uint8_t *)t13) + (uintptr_t)t15 * 152), 152);
                        {
                            {
                                uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                uint8_t t17 = (uint8_t)(t16 == ((uint8_t)1ULL));
                                if (!t17) {
                                    goto gm_lb7;
                                }
                                memmove(((uint8_t *)&gm_l4), (((uint8_t *)&F.l3) + 8), 32);
                                gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                                void * t19 = gm_l0;
                                gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)t19));
                                uint8_t t21 = (gm_eq0iqiubfm7e(((uint8_t *)&t18), ((uint8_t *)&t20)));
                                if (!t21) {
                                    goto gm_lb7;
                                }
                                F.ret = ((uint8_t)1);
                                goto gm_fret;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 649, 9);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t22 = gm_l2;
            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
            uint64_t t25 = r23;
            gm_l2 = t25;
        }
    }
gm_lb1:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_inferable_param_f80lrdi(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_inferable_param_f80lrdi F;
    void * gm_l1; /* sig */
    uint64_t gm_l2; /* i */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_tiilmfd16v3fc gm_l6; /* e */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* j */
    GM_STACK_CHECK(&F, 562u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tgsvmddj3e85e gm_l13;
    void * t12 = gm_l1;
    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 40));
    uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 40) + 8));
    uint64_t t15 = gm_l2;
    if ((uintptr_t)t15 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t15, t14, gm_srcrorgjlg51brd, 604, 12);
    uint8_t t16 = (uint8_t)((((((uint8_t *)t13) + (uintptr_t)t15 * 56) + 40))[4] != 0);
    if (t16) {
        uint32_t t17 = GM_LD(uint32_t, ((((uint8_t *)t13) + (uintptr_t)t15 * 56) + 40));
        F.l3 = t17;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t18 = F.l0;
    uint32_t t19 = F.l3;
    gm_tnnjeerolos0a t20 = gm_f_param_kind_a0aikmb(t18, t19);
    uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&t20) + 0));
    uint8_t t22 = (uint8_t)((t21 == ((uint8_t)1ULL)));
    gm_tnnjeerolos0a t23;
    GM_ST(uint8_t, (uint8_t *)&t23 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t23 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t23 + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)1ULL));
    if (t22) {
        void * t24 = gm_l1;
        gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)t24) + 64));
        gm_l4 = t25;
        gm_l5 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t27 = gm_l5;
                uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint8_t t29 = (t27 < t28);
                if (!t29) {
                    goto gm_lb1;
                }
                {
                    void * t30 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t32 = gm_l5;
                    {
                        {
                            memmove(((uint8_t *)&gm_l6), (((uint8_t *)t30) + (uintptr_t)t32 * 24), 24);
                            void * t33 = F.l0;
                            void * t34 = (void *)((uint8_t *)&gm_l6);
                            uint32_t t35 = F.l3;
                            uint8_t t36 = gm_f_effect_args_name_jgklot1(t33, t34, t35);
                            if (t36) {
                                F.ret = ((uint8_t)1);
                                goto gm_fret;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 606, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t37 = gm_l5;
                uint64_t r38; bool o39 = __builtin_add_overflow(t37, ((uint64_t)1ULL), &r38);
                uint64_t t40 = r38;
                gm_l5 = t40;
            }
        }
gm_lb1:;
    }
    void * t41 = gm_l1;
    gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)t41) + 40));
    gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
    gm_l7 = t43;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t45 = gm_l8;
            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t47 = (t45 < t46);
            if (!t47) {
                goto gm_lb6;
            }
            {
                {
                    uint64_t t48 = gm_l8;
                    void * t49 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t51 = gm_l8;
                    gm_t5v0c8ia6a5mo t52 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t49) + (uintptr_t)t51 * 56));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l13 + 0), t48);
                    GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l13 + 8), t52);
                }
                {
                    {
                        uint64_t t53 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
                        gm_l9 = t53;
                        memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l13) + 8), 56);
                        uint64_t t54 = gm_l9;
                        uint64_t t55 = gm_l2;
                        uint8_t t56 = ((t54 == t55));
                        if (t56) {
                            goto gm_lb8;
                        }
                        F.l11 = ((uint32_t)0ULL);
                        F.l12 = ((uint32_t)0ULL);
                        void * t57 = F.l0;
                        gm_t88rcucg1b7uk t58 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 16));
                        gm_closure t59 = ((gm_closure){(void *)gm_f_fn_s5mp4ph, (void *)&F.h, cx});
                        gm_f_walk_v858co7(t57, GM_CONV(gm_csguankko4lmhd, t58), t59);
                        if (gm_unw.kind) {
                            goto gm_ll44;
                        }
                        uint32_t t60 = F.l11;
                        uint32_t t61 = F.l12;
                        uint8_t t62 = (t60 > t61);
                        if (t62) {
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 610, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t63 = gm_l8;
            uint64_t r64; bool o65 = __builtin_add_overflow(t63, ((uint64_t)1ULL), &r64);
            uint64_t t66 = r64;
            gm_l8 = t66;
        }
    }
    goto gm_ls67;
gm_ll44:;
    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb6; }
        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb8; }
    }
    goto gm_lad;
gm_ls67:;
gm_lb6:;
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
__attribute__((aligned(4))) uint8_t gm_f_is_instantiation_vgsqc8f(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_b16_8 a3) {
    struct gm_fr_is_instantiation_vgsqc8f F;
    void * gm_l0; /* cx */
    void * gm_l1; /* sig */
    gm_b16_8 gm_l3; /* positional */
    gm_closure gm_l4; /* given_by_name */
    uint8_t gm_l5; /* needs_runtime */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* i */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* k */
    uint32_t gm_l26; /* g */
    uint8_t gm_l27; /* is_value */
    GM_STACK_CHECK(&F, 1782u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l28;
    uint8_t gm_l29;
    uint8_t gm_l30;
    uint8_t gm_l31;
    gm_tgsvmddj3e85e gm_l32;
    uint8_t gm_l33;
    gm_tgsvmddj3e85e gm_l34;
    uint8_t gm_l35;
    gm_ta74l48cll4ro gm_l36;
    gm_tnnjeerolos0a gm_l37;
    {
        gm_closure t55 = ((gm_closure){(void *)gm_f_given_by_name_pd5ma4t, (void *)&F.h, cx});
        gm_l4 = t55;
        gm_l5 = ((uint8_t)0);
        void * t56 = gm_l1;
        gm_b16_8 t57 = GM_LD(gm_b16_8, (((uint8_t *)t56) + 40));
        gm_l6 = t57;
        gm_l7 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t59 = gm_l7;
                uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint8_t t61 = (t59 < t60);
                if (!t61) {
                    goto gm_lb1;
                }
                {
                    void * t62 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint64_t t64 = gm_l7;
                    {
                        {
                            memmove(((uint8_t *)&F.l8), (((uint8_t *)t62) + (uintptr_t)t64 * 56), 56);
                            {
                                {
                                    {
                                        {
                                            uint8_t t65 = (uint8_t)(((((uint8_t *)&F.l8) + 40))[4] != 0);
                                            if (t65) {
                                                goto gm_lb9;
                                            }
                                            gm_l28 = ((uint8_t)1);
                                            goto gm_lb8;
                                        }
gm_lb9:;
                                        {
                                            gm_l28 = ((uint8_t)0);
                                            goto gm_lb8;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 656, 12);
                                    }
gm_lb8:;
                                    uint8_t t66 = gm_l28;
                                    if (!t66) {
                                        goto gm_lb7;
                                    }
                                    gm_closure t67 = gm_l4;
                                    void * t68 = (void *)((uint8_t *)&F.l8);
                                    gm_closure t69 = t67;
                                    gm_node *ccx70 = t69.cx;
                                    void * t71 = t69.code;
                                    uint8_t t72;
                                    if (GM_PTR_TAGGED(t71)) {
                                        t72 = ((uint8_t (*)(void *))GM_PTR_UNTAG(t71))(t68);
                                    } else {
                                        t72 = ((uint8_t (*)(void *, gm_node *, gm_node *, void *))t71)(t69.env, ccx70, NULL, t68);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll58;
                                    }
                                    if (!t72) {
                                        goto gm_lb7;
                                    }
                                    F.ret = ((uint8_t)0);
                                    goto gm_fret;
                                }
gm_lb7:;
                            }
gm_lb6:;
                            {
                                {
                                    {
                                        {
                                            uint8_t t73 = (uint8_t)(((((uint8_t *)&F.l8) + 40))[4] != 0);
                                            if (t73) {
                                                goto gm_lb14;
                                            }
                                            gm_l29 = ((uint8_t)1);
                                            goto gm_lb13;
                                        }
gm_lb14:;
                                        {
                                            gm_l29 = ((uint8_t)0);
                                            goto gm_lb13;
                                        }
gm_lb15:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 657, 12);
                                    }
gm_lb13:;
                                    uint8_t t74 = gm_l29;
                                    if (!t74) {
                                        goto gm_lb12;
                                    }
                                    {
                                        {
                                            uint8_t t75 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l8) + 32)) != 0);
                                            if (t75) {
                                                goto gm_lb17;
                                            }
                                            gm_l30 = ((uint8_t)1);
                                            goto gm_lb16;
                                        }
gm_lb17:;
                                        {
                                            gm_l30 = ((uint8_t)0);
                                            goto gm_lb16;
                                        }
gm_lb18:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 657, 34);
                                    }
gm_lb16:;
                                    uint8_t t76 = gm_l30;
                                    if (!t76) {
                                        goto gm_lb12;
                                    }
                                    void * t77 = (void *)((uint8_t *)&F.l8);
                                    uint8_t t78 = gm_f_is_site_8sr7vam(t77);
                                    uint8_t t79 = (uint8_t)!t78;
                                    if (!t79) {
                                        goto gm_lb12;
                                    }
                                    gm_l5 = ((uint8_t)1);
                                    goto gm_lb11;
                                }
gm_lb12:;
                            }
gm_lb11:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 655, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t80 = gm_l7;
                uint64_t r81; bool o82 = __builtin_add_overflow(t80, ((uint64_t)1ULL), &r81);
                uint64_t t83 = r81;
                gm_l7 = t83;
            }
        }
        goto gm_ls84;
gm_ll58:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb1; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls84:;
gm_lb1:;
    }
    {
        uint8_t t85 = gm_l5;
        uint8_t t86 = (uint8_t)!t85;
        if (t86) {
            gm_l31 = ((uint8_t)1);
        } else {
            uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
            uint8_t t88 = ((t87 == ((uint64_t)0ULL)));
            gm_l31 = t88;
        }
        uint8_t t89 = gm_l31;
        if (t89) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        gm_trqfvmjtt4sij t90;
        gm_f_list_5dhgg4i((void *)&t90, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t90;
        void * t91 = gm_l1;
        gm_b16_8 t92 = GM_LD(gm_b16_8, (((uint8_t *)t91) + 40));
        gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&t92));
        gm_l10 = t93;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t95 = gm_l11;
                uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint8_t t97 = (t95 < t96);
                if (!t97) {
                    goto gm_lb19;
                }
                {
                    {
                        uint64_t t98 = gm_l11;
                        void * t99 = GM_LD(void *, ((uint8_t *)&gm_l10));
                        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                        uint64_t t101 = gm_l11;
                        gm_t5v0c8ia6a5mo t102 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t99) + (uintptr_t)t101 * 56));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l32 + 0), t98);
                        GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l32 + 8), t102);
                    }
                    {
                        {
                            uint64_t t103 = GM_LD(uint64_t, ((uint8_t *)&gm_l32));
                            gm_l12 = t103;
                            memmove(((uint8_t *)&F.l13), (((uint8_t *)&gm_l32) + 8), 56);
                            {
                                {
                                    void * t104 = gm_l0;
                                    void * t105 = GM_LD(void *, (((uint8_t *)t104) + 384));
                                    void * t106 = gm_l1;
                                    uint64_t t107 = gm_l12;
                                    uint8_t t108 = gm_f_inferable_param_f80lrdi(t105, t106, t107);
                                    uint8_t t109 = (uint8_t)!t108;
                                    if (!t109) {
                                        goto gm_lb25;
                                    }
                                    gm_closure t110 = gm_l4;
                                    void * t111 = (void *)((uint8_t *)&F.l13);
                                    gm_closure t112 = t110;
                                    gm_node *ccx113 = t112.cx;
                                    void * t114 = t112.code;
                                    uint8_t t115;
                                    if (GM_PTR_TAGGED(t114)) {
                                        t115 = ((uint8_t (*)(void *))GM_PTR_UNTAG(t114))(t111);
                                    } else {
                                        t115 = ((uint8_t (*)(void *, gm_node *, gm_node *, void *))t114)(t112.env, ccx113, NULL, t111);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll94;
                                    }
                                    uint8_t t116 = (uint8_t)!t115;
                                    if (!t116) {
                                        goto gm_lb25;
                                    }
                                    void * t117 = (void *)((uint8_t *)&F.l13);
                                    uint8_t t118 = gm_f_is_site_8sr7vam(t117);
                                    uint8_t t119 = (uint8_t)!t118;
                                    if (!t119) {
                                        goto gm_lb25;
                                    }
                                    void * t120 = (void *)((uint8_t *)&F.l9);
                                    uint64_t t121 = gm_l12;
                                    gm_b0_1 t122 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t120, t121);
                                    if (gm_unw.kind) {
                                        goto gm_ll94;
                                    }
                                    goto gm_lb24;
                                }
gm_lb25:;
                            }
gm_lb24:;
                            goto gm_lb22;
                        }
gm_lb23:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 663, 5);
                    }
gm_lb22:;
                }
gm_lb21:;
                uint64_t t123 = gm_l11;
                uint64_t r124; bool o125 = __builtin_add_overflow(t123, ((uint64_t)1ULL), &r124);
                uint64_t t126 = r124;
                gm_l11 = t126;
            }
        }
        goto gm_ls127;
gm_ll94:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb19; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb21; }
        }
        goto gm_lad;
gm_ls127:;
gm_lb19:;
    }
    {
        uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
        uint8_t t130 = (t128 > t129);
        if (t130) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t131 = GM_LD(void *, ((uint8_t *)&F.l9));
        uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
        uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint64_t t134 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t135 = (uintptr_t)t133;
        if (t134 > t135 || t135 > (uintptr_t)t132) gm_trap_slice(t134, t135, t132, gm_srcrorgjlg51brd, 667, 14);
        uint64_t t136 = ((uintptr_t)t133) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t137;
        GM_ST(void *, (uint8_t *)&t137, (void *)(((uint8_t *)t131 + (uintptr_t)((uint64_t)0ULL) * 8)));
        GM_ST(uintptr_t, (uint8_t *)&t137 + 8, (uintptr_t)(t136));
        gm_l14 = t137;
        gm_l15 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t139 = gm_l15;
                uint64_t t140 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                uint8_t t141 = (t139 < t140);
                if (!t141) {
                    goto gm_lb26;
                }
                {
                    void * t142 = GM_LD(void *, ((uint8_t *)&gm_l14));
                    uint64_t t143 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    uint64_t t144 = gm_l15;
                    {
                        {
                            uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)t142) + (uintptr_t)t144 * 8));
                            gm_l16 = t145;
                            void * t146 = gm_l1;
                            void * t147 = GM_LD(void *, (((uint8_t *)t146) + 40));
                            uint64_t t148 = GM_LD(uint64_t, ((((uint8_t *)t146) + 40) + 8));
                            uint64_t t149 = gm_l16;
                            if ((uintptr_t)t149 >= (uintptr_t)(t148)) gm_trap_index((uintptr_t)t149, t148, gm_srcrorgjlg51brd, 668, 12);
                            {
                                {
                                    uint8_t t150 = (uint8_t)((((((uint8_t *)t147) + (uintptr_t)t149 * 56) + 40))[4] != 0);
                                    if (t150) {
                                        goto gm_lb32;
                                    }
                                    gm_l33 = ((uint8_t)1);
                                    goto gm_lb31;
                                }
gm_lb32:;
                                {
                                    gm_l33 = ((uint8_t)0);
                                    goto gm_lb31;
                                }
gm_lb33:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 668, 12);
                            }
gm_lb31:;
                            uint8_t t151 = gm_l33;
                            if (t151) {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                            goto gm_lb29;
                        }
gm_lb30:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 667, 5);
                    }
gm_lb29:;
                }
gm_lb28:;
                uint64_t t152 = gm_l15;
                uint64_t r153; bool o154 = __builtin_add_overflow(t152, ((uint64_t)1ULL), &r153);
                uint64_t t155 = r153;
                gm_l15 = t155;
            }
        }
gm_lb26:;
        void * t156 = gm_l1;
        gm_b16_8 t157 = GM_LD(gm_b16_8, (((uint8_t *)t156) + 40));
        gm_b16_8 t158 = GM_LD(gm_b16_8, ((uint8_t *)&t157));
        gm_l17 = t158;
        gm_l18 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t160 = gm_l18;
                uint64_t t161 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                uint8_t t162 = (t160 < t161);
                if (!t162) {
                    goto gm_lb34;
                }
                {
                    {
                        uint64_t t163 = gm_l18;
                        void * t164 = GM_LD(void *, ((uint8_t *)&gm_l17));
                        uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                        uint64_t t166 = gm_l18;
                        gm_t5v0c8ia6a5mo t167 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t164) + (uintptr_t)t166 * 56));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l34 + 0), t163);
                        GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l34 + 8), t167);
                    }
                    {
                        {
                            uint64_t t168 = GM_LD(uint64_t, ((uint8_t *)&gm_l34));
                            gm_l19 = t168;
                            memmove(((uint8_t *)&F.l20), (((uint8_t *)&gm_l34) + 8), 56);
                            {
                                {
                                    {
                                        {
                                            uint8_t t169 = (uint8_t)(((((uint8_t *)&F.l20) + 40))[4] != 0);
                                            if (t169) {
                                                goto gm_lb42;
                                            }
                                            gm_l35 = ((uint8_t)0);
                                            goto gm_lb41;
                                        }
gm_lb42:;
                                        {
                                            gm_l35 = ((uint8_t)1);
                                            goto gm_lb41;
                                        }
gm_lb43:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 671, 12);
                                    }
gm_lb41:;
                                    uint8_t t170 = gm_l35;
                                    if (!t170) {
                                        goto gm_lb40;
                                    }
                                    gm_closure t171 = gm_l4;
                                    void * t172 = (void *)((uint8_t *)&F.l20);
                                    gm_closure t173 = t171;
                                    gm_node *ccx174 = t173.cx;
                                    void * t175 = t173.code;
                                    uint8_t t176;
                                    if (GM_PTR_TAGGED(t175)) {
                                        t176 = ((uint8_t (*)(void *))GM_PTR_UNTAG(t175))(t172);
                                    } else {
                                        t176 = ((uint8_t (*)(void *, gm_node *, gm_node *, void *))t175)(t173.env, ccx174, NULL, t172);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll159;
                                    }
                                    uint8_t t177 = (uint8_t)!t176;
                                    if (!t177) {
                                        goto gm_lb40;
                                    }
                                    uint64_t t178 = gm_l19;
                                    void * t179 = GM_LD(void *, ((uint8_t *)&F.l9));
                                    uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                    uint64_t t181 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                    uint64_t t182 = (uintptr_t)((uint64_t)0ULL);
                                    uint64_t t183 = (uintptr_t)t181;
                                    if (t182 > t183 || t183 > (uintptr_t)t180) gm_trap_slice(t182, t183, t180, gm_srcrorgjlg51brd, 671, 73);
                                    uint64_t t184 = ((uintptr_t)t181) - (uintptr_t)((uint64_t)0ULL);
                                    gm_b16_8 t185;
                                    GM_ST(void *, (uint8_t *)&t185, (void *)(((uint8_t *)t179 + (uintptr_t)((uint64_t)0ULL) * 8)));
                                    GM_ST(uintptr_t, (uint8_t *)&t185 + 8, (uintptr_t)(t184));
                                    uint8_t t186 = 0;
                                    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t185) + 8)); i++) if (gm_eq6groq37ram(((uint8_t *)GM_LD(void *, ((uint8_t *)&t185))) + i * 8, ((uint8_t *)&t178))) { t186 = 1; break; }
                                    uint8_t t187 = (uint8_t)(!t186);
                                    if (!t187) {
                                        goto gm_lb40;
                                    }
                                    F.ret = ((uint8_t)0);
                                    goto gm_fret;
                                }
gm_lb40:;
                            }
gm_lb39:;
                            goto gm_lb37;
                        }
gm_lb38:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 670, 5);
                    }
gm_lb37:;
                }
gm_lb36:;
                uint64_t t188 = gm_l18;
                uint64_t r189; bool o190 = __builtin_add_overflow(t188, ((uint64_t)1ULL), &r189);
                uint64_t t191 = r189;
                gm_l18 = t191;
            }
        }
        goto gm_ls192;
gm_ll159:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb34; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb36; }
        }
        goto gm_lad;
gm_ls192:;
gm_lb34:;
    }
    {
        gm_b16_8 t193 = gm_l3;
        gm_l21 = t193;
        gm_l22 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t195 = gm_l22;
                uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                uint8_t t197 = (t195 < t196);
                if (!t197) {
                    goto gm_lb44;
                }
                {
                    {
                        uint64_t t198 = gm_l22;
                        void * t199 = GM_LD(void *, ((uint8_t *)&gm_l21));
                        uint64_t t200 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                        uint64_t t201 = gm_l22;
                        gm_t5si4verbkncp t202 = GM_LD(gm_t5si4verbkncp, (((uint8_t *)t199) + (uintptr_t)t201 * 96));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l36 + 0), t198);
                        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&gm_l36 + 8), t202);
                    }
                    {
                        {
                            uint64_t t203 = GM_LD(uint64_t, ((uint8_t *)&gm_l36));
                            gm_l23 = t203;
                            {
                                memmove(((uint8_t *)&F.l24), (((uint8_t *)&gm_l36) + 8), 96);
                            }
                            {
                                void * t204 = gm_l1;
                                void * t205 = GM_LD(void *, (((uint8_t *)t204) + 40));
                                uint64_t t206 = GM_LD(uint64_t, ((((uint8_t *)t204) + 40) + 8));
                                void * t207 = GM_LD(void *, ((uint8_t *)&F.l9));
                                uint64_t t208 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                uint64_t t209 = gm_l23;
                                if ((uintptr_t)t209 >= (uintptr_t)(t208)) gm_trap_index((uintptr_t)t209, t208, gm_srcrorgjlg51brd, 674, 25);
                                uint64_t t210 = GM_LD(uint64_t, (((uint8_t *)t207) + (uintptr_t)t209 * 8));
                                if ((uintptr_t)t210 >= (uintptr_t)(t206)) gm_trap_index((uintptr_t)t210, t206, gm_srcrorgjlg51brd, 674, 14);
                                memmove(((uint8_t *)&F.l25), (((uint8_t *)t205) + (uintptr_t)t210 * 56), 56);
                            }
                            uint8_t t211 = (uint8_t)(((((uint8_t *)&F.l25) + 40))[4] != 0);
                            if (t211) {
                                uint32_t t212 = GM_LD(uint32_t, (((uint8_t *)&F.l25) + 40));
                                gm_l26 = t212;
                            } else {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                            void * t213 = gm_l0;
                            void * t214 = GM_LD(void *, (((uint8_t *)t213) + 384));
                            uint32_t t215 = gm_l26;
                            gm_tnnjeerolos0a t216 = gm_f_param_kind_a0aikmb(t214, t215);
                            gm_l37 = t216;
                            {
                                {
                                    uint8_t t217 = GM_LD(uint8_t, (((uint8_t *)&gm_l37) + 0));
                                    uint8_t t218 = (uint8_t)(t217 == ((uint8_t)2ULL));
                                    if (!t218) {
                                        goto gm_lb50;
                                    }
                                    gm_l27 = ((uint8_t)1);
                                    goto gm_lb49;
                                }
gm_lb50:;
                                {
                                    gm_l27 = ((uint8_t)0);
                                    goto gm_lb49;
                                }
gm_lb51:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 676, 21);
                            }
gm_lb49:;
                            {
                                {
                                    uint8_t t219 = gm_l27;
                                    uint8_t t220 = (uint8_t)!t219;
                                    if (!t220) {
                                        goto gm_lb53;
                                    }
                                    void * t221 = gm_l0;
                                    void * t222 = (void *)((uint8_t *)&F.l24);
                                    uint8_t t223 = gm_f_denotes_type_jgfet92((void *)NULL, cx, NULL, t221, t222);
                                    if (gm_unw.kind) {
                                        goto gm_ll194;
                                    }
                                    uint8_t t224 = (uint8_t)!t223;
                                    if (!t224) {
                                        goto gm_lb53;
                                    }
                                    F.ret = ((uint8_t)0);
                                    goto gm_fret;
                                }
gm_lb53:;
                            }
gm_lb52:;
                            goto gm_lb47;
                        }
gm_lb48:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 673, 5);
                    }
gm_lb47:;
                }
gm_lb46:;
                uint64_t t225 = gm_l22;
                uint64_t r226; bool o227 = __builtin_add_overflow(t225, ((uint64_t)1ULL), &r226);
                uint64_t t228 = r226;
                gm_l22 = t228;
            }
        }
        goto gm_ls229;
gm_ll194:;
        if (gm_unw.frame == &F.h && gm_unw.label == 4) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb44; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb46; }
        }
        goto gm_lad;
gm_ls229:;
gm_lb44:;
    }
    {
        F.ret = ((uint8_t)1);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_location_function_thau9ff(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_location_function_thau9ff F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* last */
    uint32_t gm_l2; /* f */
    uint64_t gm_l3; /* k */
    uint32_t gm_l4; /* f */
    GM_STACK_CHECK_SHALLOW(&F, 399u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(0));
    gm_l1 = t7;
    {
        {
            void * t8 = gm_l0;
            uint8_t t9 = (uint8_t)(((((uint8_t *)t8) + 160))[4] != 0);
            if (!t9) {
                goto gm_lb2;
            }
            uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)t8) + 160));
            gm_l2 = t10;
            void * t11 = gm_l0;
            void * t12 = GM_LD(void *, (((uint8_t *)t11) + 384));
            void * t13 = GM_LD(void *, (((uint8_t *)t12) + 344));
            uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 344) + 8));
            uint32_t t15 = gm_l2;
            if ((uintptr_t)t15 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t15, t14, gm_srcrorgjlg51brd, 743, 16);
            gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)t13) + (uintptr_t)t15 * 200));
            gm_l1 = t16;
            gm_b16_8 t17 = gm_l1;
            gm_b16_8 t18;
            GM_ST(void *, (uint8_t *)&t18, (void *)(gm_s1f440st4mnkp));
            GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(1));
            uint8_t t19 = gm_f_starts_with_6vvt01e(t17, t18);
            uint8_t t20 = (uint8_t)!t19;
            if (t20) {
                gm_b16_8 t21 = gm_l1;
                F.ret = t21;
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t22 = gm_l0;
    uint64_t t23 = GM_LD(uint64_t, ((((uint8_t *)t22) + 840) + 8));
    gm_l3 = t23;
    {
        for (;;) {
            uint64_t t24 = gm_l3;
            uint8_t t25 = (t24 > ((uint64_t)0ULL));
            if (!t25) {
                goto gm_lb3;
            }
            {
                uint64_t t26 = gm_l3;
                uint64_t r27; bool o28 = __builtin_sub_overflow(t26, ((uint64_t)1ULL), &r27);
                if (o28) gm_trap("integer overflow in `-`", gm_srcrorgjlg51brd, 748, 9);
                uint64_t t29 = r27;
                gm_l3 = t29;
                void * t30 = gm_l0;
                void * t31 = GM_LD(void *, (((uint8_t *)t30) + 840));
                uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t30) + 840) + 8));
                uint64_t t33 = gm_l3;
                if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_srcrorgjlg51brd, 749, 14);
                uint8_t t34 = (uint8_t)((((((uint8_t *)t31) + (uintptr_t)t33 * 384) + 160))[4] != 0);
                if (t34) {
                    uint32_t t35 = GM_LD(uint32_t, ((((uint8_t *)t31) + (uintptr_t)t33 * 384) + 160));
                    gm_l4 = t35;
                } else {
                    goto gm_lb5;
                }
                void * t36 = gm_l0;
                void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
                void * t38 = GM_LD(void *, (((uint8_t *)t37) + 344));
                uint64_t t39 = GM_LD(uint64_t, ((((uint8_t *)t37) + 344) + 8));
                uint32_t t40 = gm_l4;
                if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_srcrorgjlg51brd, 750, 16);
                gm_b16_8 t41 = GM_LD(gm_b16_8, (((uint8_t *)t38) + (uintptr_t)t40 * 200));
                gm_l1 = t41;
                gm_b16_8 t42 = gm_l1;
                gm_b16_8 t43;
                GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s1f440st4mnkp));
                GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(1));
                uint8_t t44 = gm_f_starts_with_6vvt01e(t42, t43);
                uint8_t t45 = (uint8_t)!t44;
                if (t45) {
                    gm_b16_8 t46 = gm_l1;
                    F.ret = t46;
                    goto gm_fret;
                }
            }
gm_lb5:;
        }
    }
gm_lb3:;
    gm_b16_8 t47 = gm_l1;
    F.ret = t47;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_no_inference_from_fn_klvrs5n(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_no_inference_from_fn_klvrs5n F;
    void * gm_l0; /* cx */
    void * gm_l1; /* arg */
    void * gm_l2; /* v */
    gm_b16_8 gm_l4; /* name */
    gm_b16_8 gm_l6; /* elems */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    GM_STACK_CHECK(&F, 950u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l10;
    uint8_t gm_l11;
    void * t14 = gm_l2;
    {
        {
            uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)t14) + 8) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)25ULL));
            if (!t16) {
                goto gm_lb2;
            }
            {
                void * t17 = gm_l0;
                void * t18 = gm_l2;
                gm_tl874t2atnlh3 t19 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t18) + 72));
                gm_f_fn_name_at_5o2j1h9((void *)&gm_l10, (void *)NULL, cx, NULL, t17, t19);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
            if (t20) {
                gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                gm_l4 = t21;
            } else {
                {
                    void * t22 = gm_l2;
                    gm_tl874t2atnlh3 t23 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t22) + 72));
                    gm_b16_8 t24;
                    GM_ST(void *, (uint8_t *)&t24, (void *)(gm_s6kdis17b15fm));
                    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(113));
                    gm_t4gut2c9fj1kt t25;
                    gm_f_error_s6hn871((void *)&t25, (void *)NULL, cx, NULL, t23, t24);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l3 = t25;
                }
                void * t26 = (void *)((uint8_t *)&F.l3);
                gm_b16_8 t27;
                GM_ST(void *, (uint8_t *)&t27, (void *)(gm_sseb1k7dlt7ge));
                GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(66));
                gm_b0_1 t28 = gm_f_add_note_46v502s((void *)NULL, cx, NULL, t26, t27);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    void * t29 = gm_l0;
                    void * t30 = GM_LD(void *, (((uint8_t *)t29) + 384));
                    gm_b0_1 t31 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t30, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l3)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            gm_b16_8 t32 = gm_l4;
            gm_l4 = t32;
            {
                void * t33 = gm_l2;
                gm_tl874t2atnlh3 t34 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t33) + 72));
                gm_b16_8 t35 = gm_l4;
                gm_tnpifv20irnph t36;
                GM_ST(gm_b16_8, ((uint8_t *)&t36 + 0), t35);
                gm_b16_8 t37 = gm_f_format_ldnd7h1((void *)NULL, cx, NULL, t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&t37));
                gm_t4gut2c9fj1kt t39;
                gm_f_error_s6hn871((void *)&t39, (void *)NULL, cx, NULL, t34, t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l5 = t39;
            }
            {
                void * t40 = (void *)((uint8_t *)&F.l5);
                gm_b16_8 t41 = gm_l4;
                gm_b16_8 t42 = gm_l4;
                gm_t6j6smj7qoctu t43;
                GM_ST(gm_b16_8, ((uint8_t *)&t43 + 0), t41);
                GM_ST(gm_b16_8, ((uint8_t *)&t43 + 16), t42);
                gm_b16_8 t44 = gm_f_format_m4otrtu((void *)NULL, cx, NULL, &t43);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
                gm_b0_1 t46 = gm_f_add_note_46v502s((void *)NULL, cx, NULL, t40, t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t47 = gm_l0;
                void * t48 = GM_LD(void *, (((uint8_t *)t47) + 384));
                gm_b0_1 t49 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t48, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l5)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t14) + 8) + 0));
            uint8_t t51 = (uint8_t)(t50 == ((uint8_t)34ULL));
            if (!t51) {
                goto gm_lb3;
            }
            gm_b16_8 t52 = GM_LD(gm_b16_8, ((((uint8_t *)t14) + 8) + 8));
            gm_l6 = t52;
            void * t53 = gm_l1;
            {
                {
                    uint8_t t54 = GM_LD(uint8_t, ((((uint8_t *)t53) + 8) + 0));
                    uint8_t t55 = (uint8_t)(t54 == ((uint8_t)10ULL));
                    if (!t55) {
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
                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 273, 33);
            }
gm_lb4:;
            uint8_t t56 = gm_l11;
            if (t56) {
                gm_b16_8 t57 = gm_l6;
                gm_l7 = t57;
                gm_l8 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t58 = gm_l8;
                        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint8_t t60 = (t58 < t59);
                        if (!t60) {
                            goto gm_lb7;
                        }
                        {
                            void * t61 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            uint64_t t63 = gm_l8;
                            {
                                {
                                    memmove(((uint8_t *)&F.l9), (((uint8_t *)t61) + (uintptr_t)t63 * 88), 88);
                                    void * t64 = gm_l0;
                                    void * t65 = gm_l1;
                                    void * t66 = (void *)((uint8_t *)&F.l9);
                                    gm_b0_1 t67 = gm_f_no_inference_from_fn_klvrs5n((void *)NULL, cx, NULL, t64, t65, t66);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb10;
                                }
gm_lb11:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 274, 13);
                            }
gm_lb10:;
                        }
gm_lb9:;
                        uint64_t t68 = gm_l8;
                        uint64_t r69; bool o70 = __builtin_add_overflow(t68, ((uint64_t)1ULL), &r69);
                        uint64_t t71 = r69;
                        gm_l8 = t71;
                    }
                }
gm_lb7:;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            goto gm_lb1;
        }
gm_lb12:;
        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 261, 5);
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
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_normalize_value_fgo7ofj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_normalize_value_fgo7ofj F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* v */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    gm_b16_8 gm_l3; /* name */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    gm_t428ue2u3hf5g gm_l6; /* k */
    gm_t428ue2u3hf5g gm_l7; /* x */
    uint32_t gm_l8; /* p */
    gm_t88rcucg1b7uk gm_l9; /* t */
    GM_STACK_CHECK(&F, 1217u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t53at80pfdus3 gm_l11;
    uint8_t gm_l12;
    gm_tnnjeerolos0a gm_l13;
    uint8_t gm_l14;
    gm_t53at80pfdus3 gm_l15;
    gm_tkn42u7na3t81 gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    gm_thrdpodrs8pgt gm_l19;
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, (((uint8_t *)t15) + 384));
    void * t17 = (void *)(((uint8_t *)t16) + 8);
    gm_l5 = t17;
    {
        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l6 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l6 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l6 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&gm_l6 + 0), ((uint8_t)2ULL));
    }
    {
        void * t18 = gm_l5;
        gm_t88rcucg1b7uk t19 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l11, t18, GM_CONV(gm_csguankko4lmhd, t19));
    }
    {
        {
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)21ULL));
            if (!t21) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l7), (((uint8_t *)&gm_l11) + 8), 32);
            }
            {
                memmove(((uint8_t *)&gm_l6), ((uint8_t *)&gm_l7), 32);
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)19ULL));
            if (!t23) {
                goto gm_lb3;
            }
            uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)&gm_l11) + 8));
            gm_l8 = t24;
            void * t25 = gm_l0;
            void * t26 = GM_LD(void *, (((uint8_t *)t25) + 384));
            uint32_t t27 = gm_l8;
            gm_tnnjeerolos0a t28 = gm_f_param_kind_a0aikmb(t26, t27);
            gm_l13 = t28;
            {
                {
                    uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
                    uint8_t t30 = (uint8_t)(t29 == ((uint8_t)2ULL));
                    if (!t30) {
                        goto gm_lb5;
                    }
                    gm_l12 = ((uint8_t)1);
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    gm_l12 = ((uint8_t)0);
                    goto gm_lb4;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 556, 25);
            }
gm_lb4:;
            uint8_t t31 = gm_l12;
            if (t31) {
                gm_t88rcucg1b7uk t32 = gm_l1;
                gm_tkn42u7na3t81 t33;
                GM_ST(uint8_t, (uint8_t *)&t33 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t33 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t33), t32);
                ((uint8_t *)&t33)[4] = 1;
                F.ret = t33;
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)22ULL));
            if (!t35) {
                goto gm_lb7;
            }
            gm_t88rcucg1b7uk t36 = gm_l2;
            void * t37 = gm_l5;
            gm_t88rcucg1b7uk t38 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t39 = (gm_eq9m6mvtmgde(((uint8_t *)&t36), ((uint8_t *)&t38)));
            if (t39) {
                gm_t88rcucg1b7uk t40 = gm_l1;
                gm_tkn42u7na3t81 t41;
                GM_ST(uint8_t, (uint8_t *)&t41 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t41 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t41), t40);
                ((uint8_t *)&t41)[4] = 1;
                F.ret = t41;
                goto gm_fret;
            }
            void * t42 = gm_l0;
            gm_tl874t2atnlh3 t43 = gm_l4;
            gm_b16_8 t44 = gm_l3;
            void * t45 = gm_l0;
            gm_t88rcucg1b7uk t46 = gm_l1;
            gm_b16_8 t47 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t45, t46);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t48 = gm_l3;
            void * t49 = gm_l0;
            gm_t88rcucg1b7uk t50 = gm_l2;
            gm_b16_8 t51 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t49, t50);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t0uuhaljsf410 t52;
            GM_ST(gm_b16_8, ((uint8_t *)&t52 + 0), t44);
            GM_ST(gm_b16_8, ((uint8_t *)&t52 + 16), t47);
            GM_ST(gm_b16_8, ((uint8_t *)&t52 + 32), t48);
            GM_ST(gm_b16_8, ((uint8_t *)&t52 + 48), t51);
            gm_b16_8 t53 = gm_f_format_kj30rlk((void *)NULL, cx, NULL, &t52);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&t53));
            gm_b0_1 t55 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t42, t43, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tkn42u7na3t81 t56;
            memset(&t56, 0, sizeof t56);
            F.ret = t56;
            goto gm_fret;
        }
gm_lb7:;
        {
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 554, 5);
    }
gm_lb1:;
    {
        void * t57 = gm_l5;
        gm_t88rcucg1b7uk t58 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l15, t57, GM_CONV(gm_csguankko4lmhd, t58));
    }
    {
        {
            uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t60 = (uint8_t)(t59 == ((uint8_t)21ULL));
            if (!t60) {
                goto gm_lb10;
            }
            gm_l14 = ((uint8_t)0);
            goto gm_lb9;
        }
gm_lb10:;
        {
            gm_l14 = ((uint8_t)1);
            goto gm_lb9;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 565, 8);
    }
gm_lb9:;
    uint8_t t61 = gm_l14;
    if (t61) {
        void * t62 = gm_l0;
        gm_tl874t2atnlh3 t63 = gm_l4;
        gm_b16_8 t64 = gm_l3;
        gm_tnpifv20irnph t65;
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t64);
        gm_b16_8 t66 = gm_f_format_3ifsvek((void *)NULL, cx, NULL, t65);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&t66));
        gm_b0_1 t68 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t62, t63, t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tkn42u7na3t81 t69;
        memset(&t69, 0, sizeof t69);
        F.ret = t69;
        goto gm_fret;
    }
    {
        {
            uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)0ULL));
            if (!t71) {
                goto gm_lb13;
            }
            gm_t88rcucg1b7uk t72 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
            gm_l9 = t72;
            gm_t88rcucg1b7uk t73 = gm_l9;
            gm_t88rcucg1b7uk t74 = gm_l2;
            uint8_t t75 = (gm_eq9m6mvtmgde(((uint8_t *)&t73), ((uint8_t *)&t74)));
            if (t75) {
                gm_l18 = ((uint8_t)1);
            } else {
                void * t76 = gm_l5;
                gm_t88rcucg1b7uk t77 = gm_l9;
                uint8_t t78 = gm_f_is_integer_8d4f9ek(t76, GM_CONV(gm_csguankko4lmhd, t77));
                uint8_t t79 = (uint8_t)!t78;
                gm_l18 = t79;
            }
            uint8_t t80 = gm_l18;
            if (t80) {
                gm_l17 = ((uint8_t)1);
            } else {
                void * t81 = gm_l5;
                gm_t88rcucg1b7uk t82 = gm_l2;
                uint8_t t83 = gm_f_is_integer_8d4f9ek(t81, GM_CONV(gm_csguankko4lmhd, t82));
                uint8_t t84 = (uint8_t)!t83;
                gm_l17 = t84;
            }
            uint8_t t85 = gm_l17;
            if (t85) {
                gm_t88rcucg1b7uk t86 = gm_l1;
                gm_tkn42u7na3t81 t87;
                GM_ST(uint8_t, (uint8_t *)&t87 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t87 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t87), t86);
                ((uint8_t *)&t87)[4] = 1;
                F.ret = t87;
                goto gm_fret;
            }
            {
                void * t88 = gm_l0;
                void * t89 = GM_LD(void *, (((uint8_t *)t88) + 384));
                gm_t428ue2u3hf5g t90 = GM_LD(gm_t428ue2u3hf5g, ((uint8_t *)&gm_l6));
                gm_f_key_int_pqscuvn((void *)&gm_l19, (void *)NULL, cx, NULL, t89, &t90);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t91 = (uint8_t)((((uint8_t *)&gm_l19))[48] != 0);
            if (t91) {
                memmove(((uint8_t *)&F.l10), ((uint8_t *)&gm_l19), 48);
            } else {
                gm_tkn42u7na3t81 t92;
                memset(&t92, 0, sizeof t92);
                F.ret = t92;
                goto gm_fret;
            }
            {
                void * t93 = gm_l0;
                void * t94 = GM_LD(void *, (((uint8_t *)t93) + 384));
                gm_t88rcucg1b7uk t95 = gm_l2;
                uint8_t t96 = gm_f_int_fits_imbqv0c((void *)NULL, cx, NULL, t94, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l10)), t95);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t97 = (uint8_t)!t96;
                if (t97) {
                    {
                        void * t98 = gm_l0;
                        gm_tl874t2atnlh3 t99 = gm_l4;
                        gm_b16_8 t100 = gm_l3;
                        gm_b16_8 t101 = gm_f_show_int_ub6npub((void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l10)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t102 = gm_l0;
                        gm_t88rcucg1b7uk t103 = gm_l2;
                        gm_b16_8 t104 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t102, t103);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tfeab279c16rr t105;
                        GM_ST(gm_b16_8, ((uint8_t *)&t105 + 0), t100);
                        GM_ST(gm_b16_8, ((uint8_t *)&t105 + 16), t101);
                        GM_ST(gm_b16_8, ((uint8_t *)&t105 + 32), t104);
                        gm_b16_8 t106 = gm_f_format_r57fu0b((void *)NULL, cx, NULL, &t105);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
                        gm_b0_1 t108 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t98, t99, t107);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_tkn42u7na3t81 t109;
                    memset(&t109, 0, sizeof t109);
                    F.ret = t109;
                    goto gm_fret;
                }
            }
            {
                void * t110 = gm_l5;
                void * t111 = gm_l0;
                void * t112 = GM_LD(void *, (((uint8_t *)t111) + 384));
                gm_t88rcucg1b7uk t113 = gm_l2;
                gm_t428ue2u3hf5g t114;
                gm_f_int_key_dmcraup((void *)&t114, (void *)NULL, cx, NULL, t112, t113, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l10)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t53at80pfdus3 t115;
                GM_ST(uint8_t, (uint8_t *)&t115 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t115 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t115 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t115 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t115 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)21ULL));
                GM_ST(gm_t428ue2u3hf5g, ((uint8_t *)&t115 + 8), t114);
                gm_t88rcucg1b7uk t116 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t110, &t115);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tkn42u7na3t81 t117;
                GM_ST(uint8_t, (uint8_t *)&t117 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t117 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t117), t116);
                ((uint8_t *)&t117)[4] = 1;
                F.ret = t117;
                goto gm_fret;
            }
            gm_l16 = GM_ZERO(gm_tkn42u7na3t81);
            goto gm_lb12;
        }
gm_lb13:;
        gm_t88rcucg1b7uk t118 = gm_l1;
        gm_tkn42u7na3t81 t119;
        GM_ST(uint8_t, (uint8_t *)&t119 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t119 + 6, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t119), t118);
        ((uint8_t *)&t119)[4] = 1;
        F.ret = t119;
        goto gm_fret;
        gm_l16 = GM_ZERO(gm_tkn42u7na3t81);
    }
gm_lb12:;
    gm_tkn42u7na3t81 t120 = gm_l16;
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
__attribute__((aligned(4))) gm_b16_8 gm_f_order_generic_args_m8gcs0c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_b16_8 a3, void * a4, gm_b16_8 a5) {
    struct gm_fr_order_generic_args_m8gcs0c F;
    void * gm_l0; /* cx */
    void * gm_l1; /* out */
    gm_b16_8 gm_l2; /* slot */
    gm_b16_8 gm_l3; /* written */
    void * gm_l4; /* iter_pre */
    uint8_t gm_l7; /* reordered */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* k */
    gm_b16_8 gm_l11; /* order */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* i */
    gm_tf5srh4mp4b3i gm_l15; /* found */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* n */
    gm_tf1bjg81u0glv gm_l19; /* ip */
    uint64_t gm_l20; /* n */
    void * gm_l21; /* v */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* i */
    void * gm_l25; /* v */
    GM_STACK_CHECK(&F, 1362u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    F.l5 = a5;
    gm_td38of7a349nj gm_l26;
    gm_trqfvmjtt4sij t24;
    gm_f_list_ir0h3tc_2((void *)&t24, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l6 = t24;
    gm_l7 = ((uint8_t)0);
    gm_l9 = ((uint64_t)1ULL);
    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t26 = (t25 > ((uint64_t)1ULL) ? t25 : ((uint64_t)1ULL));
    gm_l8 = t26;
    {
        for (;;) {
            uint64_t t28 = gm_l9;
            uint64_t t29 = gm_l8;
            uint8_t t30 = (t28 < t29);
            if (!t30) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t31 = gm_l9;
                        gm_l10 = t31;
                        void * t32 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t34 = gm_l10;
                        uint64_t r35; bool o36 = __builtin_sub_overflow(t34, ((uint64_t)1ULL), &r35);
                        if (o36) gm_trap("integer overflow in `-`", gm_srcrorgjlg51brd, 495, 20);
                        uint64_t t37 = r35;
                        if ((uintptr_t)t37 >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)t37, t33, gm_srcrorgjlg51brd, 495, 12);
                        uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)t32) + (uintptr_t)t37 * 8));
                        void * t39 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t41 = gm_l10;
                        if ((uintptr_t)t41 >= (uintptr_t)(t40)) gm_trap_index((uintptr_t)t41, t40, gm_srcrorgjlg51brd, 495, 29);
                        uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)t39) + (uintptr_t)t41 * 8));
                        uint8_t t43 = (t38 > t42);
                        if (t43) {
                            gm_l7 = ((uint8_t)1);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 494, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t44 = gm_l9;
            uint64_t r45; bool o46 = __builtin_add_overflow(t44, ((uint64_t)1ULL), &r45);
            uint64_t t47 = r45;
            gm_l9 = t47;
        }
    }
gm_lb1:;
    void * t48 = gm_l4;
    uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)t48) + 8));
    uint8_t t50 = (t49 > ((uint64_t)0ULL));
    if (t50) {
        gm_b16_8 t51 = gm_l3;
        gm_l11 = t51;
        gm_b16_8 t52 = gm_l11;
        gm_closure t53 = ((gm_closure){(void *)gm_f_fn_8roqsm7, (void *)&F.h, cx});
        gm_f_stable_sort_by_spa1mja(t52, t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t54 = gm_l11;
        gm_l12 = t54;
        gm_l13 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t56 = gm_l13;
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint8_t t58 = (t56 < t57);
                if (!t58) {
                    goto gm_lb6;
                }
                {
                    void * t59 = GM_LD(void *, ((uint8_t *)&gm_l12));
                    uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                    uint64_t t61 = gm_l13;
                    {
                        {
                            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)t59) + (uintptr_t)t61 * 8));
                            gm_l14 = t62;
                            gm_tf5srh4mp4b3i t63;
                            memset(&t63, 0, sizeof t63);
                            gm_l15 = t63;
                            void * t64 = gm_l4;
                            gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)t64));
                            gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
                            gm_l16 = t66;
                            gm_l17 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t68 = gm_l17;
                                    uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                    uint8_t t70 = (t68 < t69);
                                    if (!t70) {
                                        goto gm_lb11;
                                    }
                                    {
                                        {
                                            uint64_t t71 = gm_l17;
                                            void * t72 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                            uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                            uint64_t t74 = gm_l17;
                                            gm_tf1bjg81u0glv t75 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)t72) + (uintptr_t)t74 * 24));
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l26 + 0), t71);
                                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&gm_l26 + 8), t75);
                                        }
                                        {
                                            {
                                                uint64_t t76 = GM_LD(uint64_t, ((uint8_t *)&gm_l26));
                                                gm_l18 = t76;
                                                memmove(((uint8_t *)&gm_l19), (((uint8_t *)&gm_l26) + 8), 24);
                                                uint64_t t77 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                                                uint64_t t78 = gm_l14;
                                                uint8_t t79 = ((t77 == t78));
                                                if (t79) {
                                                    uint64_t t80 = gm_l18;
                                                    gm_tf5srh4mp4b3i t81;
                                                    GM_ST(uint8_t, (uint8_t *)&t81 + 9, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t81 + 10, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t81 + 12, 0);
                                                    GM_ST(uint64_t, ((uint8_t *)&t81), t80);
                                                    ((uint8_t *)&t81)[8] = 1;
                                                    gm_l15 = t81;
                                                }
                                                goto gm_lb14;
                                            }
gm_lb15:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 503, 13);
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                    uint64_t t82 = gm_l17;
                                    uint64_t r83; bool o84 = __builtin_add_overflow(t82, ((uint64_t)1ULL), &r83);
                                    uint64_t t85 = r83;
                                    gm_l17 = t85;
                                }
                            }
gm_lb11:;
                            {
                                {
                                    uint8_t t86 = (uint8_t)((((uint8_t *)&gm_l15))[8] != 0);
                                    if (!t86) {
                                        goto gm_lb17;
                                    }
                                    uint64_t t87 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                                    gm_l20 = t87;
                                    void * t88 = (void *)((uint8_t *)&F.l6);
                                    void * t89 = gm_l4;
                                    void * t90 = GM_LD(void *, ((uint8_t *)t89));
                                    uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)t89) + 8));
                                    uint64_t t92 = gm_l20;
                                    if ((uintptr_t)t92 >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)t92, t91, gm_srcrorgjlg51brd, 507, 28);
                                    gm_b16_8 t93 = GM_LD(gm_b16_8, ((((uint8_t *)t90) + (uintptr_t)t92 * 24) + 8));
                                    gm_b16_8 t94 = GM_LD(gm_b16_8, ((uint8_t *)&t93));
                                    gm_b0_1 t95 = gm_f_extend_nkql463_2((void *)NULL, cx, NULL, t88, t94);
                                    if (gm_unw.kind) {
                                        goto gm_ll55;
                                    }
                                    void * t96 = gm_l4;
                                    uint64_t t97 = gm_l20;
                                    gm_tf1bjg81u0glv t98;
                                    gm_f_remove_iqb0btt((void *)&t98, t96, t97);
                                    goto gm_lb16;
                                }
gm_lb17:;
                                {
                                    void * t99 = gm_l1;
                                    void * t100 = GM_LD(void *, ((uint8_t *)t99));
                                    uint64_t t101 = GM_LD(uint64_t, (((uint8_t *)t99) + 8));
                                    void * t102 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                    uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                    uint64_t t104 = gm_l14;
                                    if ((uintptr_t)t104 >= (uintptr_t)(t103)) gm_trap_index((uintptr_t)t104, t103, gm_srcrorgjlg51brd, 510, 30);
                                    uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)t102) + (uintptr_t)t104 * 8));
                                    if ((uintptr_t)t105 >= (uintptr_t)(t101)) gm_trap_index((uintptr_t)t105, t101, gm_srcrorgjlg51brd, 510, 26);
                                    void * t106 = gm_f_new_ve8bb01_2((void *)NULL, cx, NULL, &(*(gm_th7vjdre624ls *)(((uint8_t *)t100) + (uintptr_t)t105 * 88)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k2hvdevglqo)));
                                    if (gm_unw.kind) {
                                        goto gm_ll55;
                                    }
                                    gm_l21 = t106;
                                }
                                {
                                    void * t107 = gm_l1;
                                    void * t108 = GM_LD(void *, ((uint8_t *)t107));
                                    uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)t107) + 8));
                                    void * t110 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                    uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                    uint64_t t112 = gm_l14;
                                    if ((uintptr_t)t112 >= (uintptr_t)(t111)) gm_trap_index((uintptr_t)t112, t111, gm_srcrorgjlg51brd, 511, 21);
                                    uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)t110) + (uintptr_t)t112 * 8));
                                    if ((uintptr_t)t113 >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)t113, t109, gm_srcrorgjlg51brd, 511, 17);
                                    void * t114 = gm_l0;
                                    void * t115 = gm_l21;
                                    void * t116 = (void *)((uint8_t *)&F.l6);
                                    void * t117 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t114, t115, t116);
                                    if (gm_unw.kind) {
                                        goto gm_ll55;
                                    }
                                    memmove((((uint8_t *)t108) + (uintptr_t)t113 * 88), ((uint8_t *)t117), 88);
                                }
                            }
gm_lb16:;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 501, 9);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t118 = gm_l13;
                uint64_t r119; bool o120 = __builtin_add_overflow(t118, ((uint64_t)1ULL), &r119);
                uint64_t t121 = r119;
                gm_l13 = t121;
            }
        }
        goto gm_ls122;
gm_ll55:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb6; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb8; }
        }
        goto gm_lad;
gm_ls122:;
gm_lb6:;
    } else {
        uint8_t t123 = gm_l7;
        if (t123) {
            gm_b16_8 t124 = gm_l3;
            gm_l22 = t124;
            gm_l23 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t126 = gm_l23;
                    uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                    uint8_t t128 = (t126 < t127);
                    if (!t128) {
                        goto gm_lb18;
                    }
                    {
                        void * t129 = GM_LD(void *, ((uint8_t *)&gm_l22));
                        uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                        uint64_t t131 = gm_l23;
                        {
                            {
                                uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)t129) + (uintptr_t)t131 * 8));
                                gm_l24 = t132;
                                {
                                    void * t133 = gm_l1;
                                    void * t134 = GM_LD(void *, ((uint8_t *)t133));
                                    uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)t133) + 8));
                                    void * t136 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                    uint64_t t137 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                    uint64_t t138 = gm_l24;
                                    if ((uintptr_t)t138 >= (uintptr_t)(t137)) gm_trap_index((uintptr_t)t138, t137, gm_srcrorgjlg51brd, 516, 26);
                                    uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)t136) + (uintptr_t)t138 * 8));
                                    if ((uintptr_t)t139 >= (uintptr_t)(t135)) gm_trap_index((uintptr_t)t139, t135, gm_srcrorgjlg51brd, 516, 22);
                                    void * t140 = gm_f_new_ve8bb01_2((void *)NULL, cx, NULL, &(*(gm_th7vjdre624ls *)(((uint8_t *)t134) + (uintptr_t)t139 * 88)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kl1u6nba7uk)));
                                    if (gm_unw.kind) {
                                        goto gm_ll125;
                                    }
                                    gm_l25 = t140;
                                }
                                {
                                    void * t141 = gm_l1;
                                    void * t142 = GM_LD(void *, ((uint8_t *)t141));
                                    uint64_t t143 = GM_LD(uint64_t, (((uint8_t *)t141) + 8));
                                    void * t144 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                    uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                    uint64_t t146 = gm_l24;
                                    if ((uintptr_t)t146 >= (uintptr_t)(t145)) gm_trap_index((uintptr_t)t146, t145, gm_srcrorgjlg51brd, 517, 17);
                                    uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)t144) + (uintptr_t)t146 * 8));
                                    if ((uintptr_t)t147 >= (uintptr_t)(t143)) gm_trap_index((uintptr_t)t147, t143, gm_srcrorgjlg51brd, 517, 13);
                                    void * t148 = gm_l0;
                                    void * t149 = gm_l25;
                                    void * t150 = (void *)((uint8_t *)&F.l6);
                                    void * t151 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t148, t149, t150);
                                    if (gm_unw.kind) {
                                        goto gm_ll125;
                                    }
                                    memmove((((uint8_t *)t142) + (uintptr_t)t147 * 88), ((uint8_t *)t151), 88);
                                }
                                goto gm_lb21;
                            }
gm_lb22:;
                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 515, 9);
                        }
gm_lb21:;
                    }
gm_lb20:;
                    uint64_t t152 = gm_l23;
                    uint64_t r153; bool o154 = __builtin_add_overflow(t152, ((uint64_t)1ULL), &r153);
                    uint64_t t155 = r153;
                    gm_l23 = t155;
                }
            }
            goto gm_ls156;
gm_ll125:;
            if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb18; }
                if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb20; }
            }
            goto gm_lad;
gm_ls156:;
gm_lb18:;
        }
    }
    gm_b16_8 t157 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
    F.ret = t157;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void * gm_f_param_default_h93ci1m(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, void * a3, gm_t88rcucg1b7uk a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_report_cannot_infer_tor1q4u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_report_cannot_infer_tor1q4u F;
    void * gm_l0; /* cx */
    void * gm_l1; /* sig */
    uint32_t gm_l2; /* pid */
    gm_b16_8 gm_l3; /* values */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    uint8_t gm_l6; /* array_for_slice */
    uint8_t gm_l7; /* pointer_for_slice */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    void * gm_l12; /* v */
    gm_b16_8 gm_l13; /* hint */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    void * gm_l18; /* v */
    gm_t88rcucg1b7uk gm_l19; /* vt */
    gm_b16_8 gm_l22; /* pname */
    gm_b16_8 gm_l23; /* how */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* k */
    GM_STACK_CHECK(&F, 2787u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tgsvmddj3e85e gm_l28;
    uint8_t gm_l29;
    gm_t53at80pfdus3 gm_l30;
    uint8_t gm_l31;
    gm_t53at80pfdus3 gm_l32;
    uint8_t gm_l33;
    gm_t53at80pfdus3 gm_l34;
    gm_b16_8 gm_l35;
    gm_b16_8 gm_l36;
    gm_tgsvmddj3e85e gm_l37;
    uint8_t gm_l38;
    gm_t53at80pfdus3 gm_l39;
    uint8_t gm_l40;
    uint8_t gm_l41;
    gm_t53at80pfdus3 gm_l42;
    gm_tgsvmddj3e85e gm_l43;
    {
        void * t36 = gm_l0;
        void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
        void * t38 = (void *)(((uint8_t *)t37) + 8);
        gm_l5 = t38;
        gm_l6 = ((uint8_t)0);
        gm_l7 = ((uint8_t)0);
        void * t39 = gm_l1;
        gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)t39) + 40));
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&t40));
        gm_l8 = t41;
        gm_l9 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t42 = gm_l9;
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t44 = (t42 < t43);
                if (!t44) {
                    goto gm_lb1;
                }
                {
                    {
                        uint64_t t45 = gm_l9;
                        void * t46 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t48 = gm_l9;
                        gm_t5v0c8ia6a5mo t49 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t46) + (uintptr_t)t48 * 56));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l28 + 0), t45);
                        GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l28 + 8), t49);
                    }
                    {
                        {
                            uint64_t t50 = GM_LD(uint64_t, ((uint8_t *)&gm_l28));
                            gm_l10 = t50;
                            {
                                memmove(((uint8_t *)&F.l11), (((uint8_t *)&gm_l28) + 8), 56);
                            }
                            void * t51 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t53 = gm_l10;
                            if ((uintptr_t)t53 >= (uintptr_t)(t52)) gm_trap_index((uintptr_t)t53, t52, gm_srcrorgjlg51brd, 405, 14);
                            uint8_t t54 = (uint8_t)(GM_LD(void *, (((uint8_t *)t51) + (uintptr_t)t53 * 8)) != 0);
                            if (t54) {
                                void * t55 = GM_LD(void *, (((uint8_t *)t51) + (uintptr_t)t53 * 8));
                                gm_l12 = t55;
                            } else {
                                goto gm_lb3;
                            }
                            {
                                void * t56 = gm_l5;
                                gm_t88rcucg1b7uk t57 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l11) + 16));
                                gm_f_kind_jcnt4hm((void *)&gm_l30, t56, GM_CONV(gm_csguankko4lmhd, t57));
                            }
                            {
                                {
                                    uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                                    uint8_t t59 = (uint8_t)(t58 == ((uint8_t)10ULL));
                                    if (!t59) {
                                        goto gm_lb7;
                                    }
                                    gm_l29 = ((uint8_t)0);
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    gm_l29 = ((uint8_t)1);
                                    goto gm_lb6;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 406, 12);
                            }
gm_lb6:;
                            uint8_t t60 = gm_l29;
                            if (t60) {
                                goto gm_lb3;
                            }
                            {
                                void * t61 = gm_l5;
                                void * t62 = gm_l12;
                                gm_t88rcucg1b7uk t63 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t62));
                                gm_f_kind_jcnt4hm((void *)&gm_l32, t61, GM_CONV(gm_csguankko4lmhd, t63));
                            }
                            {
                                {
                                    uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l32) + 0));
                                    uint8_t t65 = (uint8_t)(t64 == ((uint8_t)11ULL));
                                    if (!t65) {
                                        goto gm_lb10;
                                    }
                                    gm_l31 = ((uint8_t)1);
                                    goto gm_lb9;
                                }
gm_lb10:;
                                {
                                    gm_l31 = ((uint8_t)0);
                                    goto gm_lb9;
                                }
gm_lb11:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 407, 12);
                            }
gm_lb9:;
                            uint8_t t66 = gm_l31;
                            if (t66) {
                                gm_l6 = ((uint8_t)1);
                            }
                            {
                                void * t67 = gm_l5;
                                void * t68 = gm_l0;
                                void * t69 = (void *)(((uint8_t *)t68) + 440);
                                void * t70 = gm_l0;
                                void * t71 = GM_LD(void *, (((uint8_t *)t70) + 384));
                                void * t72 = gm_l12;
                                gm_t88rcucg1b7uk t73 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t72));
                                gm_t88rcucg1b7uk t74 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t69, t71, t73);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_f_kind_jcnt4hm((void *)&gm_l34, t67, GM_CONV(gm_csguankko4lmhd, t74));
                            }
                            {
                                {
                                    uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&gm_l34) + 0));
                                    uint8_t t76 = (uint8_t)(t75 == ((uint8_t)8ULL));
                                    if (!t76) {
                                        goto gm_lb13;
                                    }
                                    gm_l33 = ((uint8_t)1);
                                    goto gm_lb12;
                                }
gm_lb13:;
                                {
                                    gm_l33 = ((uint8_t)0);
                                    goto gm_lb12;
                                }
gm_lb14:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 408, 12);
                            }
gm_lb12:;
                            uint8_t t77 = gm_l33;
                            if (t77) {
                                gm_l7 = ((uint8_t)1);
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 404, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t78 = gm_l9;
                uint64_t r79; bool o80 = __builtin_add_overflow(t78, ((uint64_t)1ULL), &r79);
                uint64_t t81 = r79;
                gm_l9 = t81;
            }
        }
gm_lb1:;
    }
    {
        uint8_t t82 = gm_l6;
        if (t82) {
            gm_b16_8 t83;
            GM_ST(void *, (uint8_t *)&t83, (void *)(gm_stl5olh2jfr0d));
            GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(39));
            gm_l13 = t83;
        } else {
            {
                {
                    uint8_t t84 = gm_l7;
                    if (!t84) {
                        goto gm_lb16;
                    }
                    void * t85 = gm_l1;
                    gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)t85));
                    gm_b16_8 t87;
                    GM_ST(void *, (uint8_t *)&t87, (void *)(gm_srv4cua6q51nq));
                    GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(4));
                    uint8_t t88 = (gm_eq0iqiubfm7e(((uint8_t *)&t86), ((uint8_t *)&t87)));
                    if (!t88) {
                        goto gm_lb16;
                    }
                    gm_b16_8 t89;
                    GM_ST(void *, (uint8_t *)&t89, (void *)(gm_sg7ronlh5k7js));
                    GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(83));
                    gm_l35 = t89;
                    goto gm_lb15;
                }
gm_lb16:;
                uint8_t t90 = gm_l7;
                if (t90) {
                    gm_b16_8 t91;
                    GM_ST(void *, (uint8_t *)&t91, (void *)(gm_sgj7bt7nru3s1));
                    GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(26));
                    gm_l36 = t91;
                } else {
                    gm_b16_8 t92;
                    GM_ST(void *, (uint8_t *)&t92, (void *)(gm_sr4qbrk6tlgaa));
                    GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(0));
                    gm_l36 = t92;
                }
                gm_b16_8 t93 = gm_l36;
                gm_l35 = t93;
            }
gm_lb15:;
            gm_b16_8 t94 = gm_l35;
            gm_l13 = t94;
        }
        void * t95 = gm_l1;
        gm_b16_8 t96 = GM_LD(gm_b16_8, (((uint8_t *)t95) + 40));
        gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)&t96));
        gm_l14 = t97;
        gm_l15 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t98 = gm_l15;
                uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                uint8_t t100 = (t98 < t99);
                if (!t100) {
                    goto gm_lb17;
                }
                {
                    {
                        uint64_t t101 = gm_l15;
                        void * t102 = GM_LD(void *, ((uint8_t *)&gm_l14));
                        uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        uint64_t t104 = gm_l15;
                        gm_t5v0c8ia6a5mo t105 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t102) + (uintptr_t)t104 * 56));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l37 + 0), t101);
                        GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l37 + 8), t105);
                    }
                    {
                        {
                            uint64_t t106 = GM_LD(uint64_t, ((uint8_t *)&gm_l37));
                            gm_l16 = t106;
                            {
                                memmove(((uint8_t *)&F.l17), (((uint8_t *)&gm_l37) + 8), 56);
                            }
                            void * t107 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t109 = gm_l16;
                            if ((uintptr_t)t109 >= (uintptr_t)(t108)) gm_trap_index((uintptr_t)t109, t108, gm_srcrorgjlg51brd, 422, 14);
                            uint8_t t110 = (uint8_t)(GM_LD(void *, (((uint8_t *)t107) + (uintptr_t)t109 * 8)) != 0);
                            if (t110) {
                                void * t111 = GM_LD(void *, (((uint8_t *)t107) + (uintptr_t)t109 * 8));
                                gm_l18 = t111;
                            } else {
                                goto gm_lb19;
                            }
                            {
                                void * t112 = gm_l5;
                                gm_t88rcucg1b7uk t113 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l17) + 16));
                                gm_f_kind_jcnt4hm((void *)&gm_l39, t112, GM_CONV(gm_csguankko4lmhd, t113));
                            }
                            {
                                {
                                    uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)&gm_l39) + 0));
                                    uint8_t t115 = (uint8_t)(t114 == ((uint8_t)14ULL));
                                    if (!t115) {
                                        goto gm_lb23;
                                    }
                                    gm_l38 = ((uint8_t)0);
                                    goto gm_lb22;
                                }
gm_lb23:;
                                {
                                    gm_l38 = ((uint8_t)1);
                                    goto gm_lb22;
                                }
gm_lb24:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 423, 12);
                            }
gm_lb22:;
                            uint8_t t116 = gm_l38;
                            if (t116) {
                                goto gm_lb19;
                            }
                            void * t117 = gm_l0;
                            void * t118 = (void *)(((uint8_t *)t117) + 440);
                            void * t119 = gm_l0;
                            void * t120 = GM_LD(void *, (((uint8_t *)t119) + 384));
                            void * t121 = gm_l18;
                            gm_t88rcucg1b7uk t122 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t121));
                            gm_t88rcucg1b7uk t123 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t118, t120, t122);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l19 = t123;
                            {
                                void * t124 = gm_l5;
                                gm_t88rcucg1b7uk t125 = gm_l19;
                                gm_f_kind_jcnt4hm((void *)&gm_l42, t124, GM_CONV(gm_csguankko4lmhd, t125));
                            }
                            {
                                {
                                    uint8_t t126 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                                    uint8_t t127 = (uint8_t)(t126 == ((uint8_t)14ULL));
                                    if (!t127) {
                                        goto gm_lb26;
                                    }
                                    gm_l41 = ((uint8_t)1);
                                    goto gm_lb25;
                                }
gm_lb26:;
                                {
                                    gm_l41 = ((uint8_t)0);
                                    goto gm_lb25;
                                }
gm_lb27:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 425, 12);
                            }
gm_lb25:;
                            uint8_t t128 = gm_l41;
                            if (t128) {
                                gm_l40 = ((uint8_t)1);
                            } else {
                                void * t129 = gm_l5;
                                gm_t88rcucg1b7uk t130 = gm_l19;
                                uint8_t t131 = gm_f_mentions_error_37knu7r(t129, GM_CONV(gm_csguankko4lmhd, t130));
                                gm_l40 = t131;
                            }
                            uint8_t t132 = gm_l40;
                            if (t132) {
                                goto gm_lb19;
                            }
                            {
                                void * t133 = gm_l18;
                                gm_tl874t2atnlh3 t134 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t133) + 72));
                                void * t135 = gm_l1;
                                gm_b16_8 t136 = GM_LD(gm_b16_8, ((uint8_t *)t135));
                                void * t137 = gm_l0;
                                gm_t88rcucg1b7uk t138 = gm_l19;
                                gm_b16_8 t139 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t137, t138);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6j6smj7qoctu t140;
                                GM_ST(gm_b16_8, ((uint8_t *)&t140 + 0), t136);
                                GM_ST(gm_b16_8, ((uint8_t *)&t140 + 16), t139);
                                gm_b16_8 t141 = gm_f_format_gnka841((void *)NULL, cx, NULL, &t140);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)&t141));
                                gm_t4gut2c9fj1kt t143;
                                gm_f_error_s6hn871((void *)&t143, (void *)NULL, cx, NULL, t134, t142);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l20 = t143;
                            }
                            {
                                {
                                    void * t144 = gm_l1;
                                    gm_b16_8 t145 = GM_LD(gm_b16_8, ((uint8_t *)t144));
                                    gm_b16_8 t146;
                                    GM_ST(void *, (uint8_t *)&t146, (void *)(gm_soim4k70n6bc7));
                                    GM_ST(uintptr_t, (uint8_t *)&t146 + 8, (uintptr_t)(2));
                                    uint8_t t147 = (gm_eq0iqiubfm7e(((uint8_t *)&t145), ((uint8_t *)&t146)));
                                    if (!t147) {
                                        goto gm_lb29;
                                    }
                                    uint32_t t148 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
                                    void * t149 = gm_l18;
                                    uint32_t t150 = GM_LD(uint32_t, ((((uint8_t *)t149) + 72) + 4));
                                    uint8_t t151 = (t148 < t150);
                                    if (!t151) {
                                        goto gm_lb29;
                                    }
                                    void * t152 = gm_l18;
                                    uint32_t t153 = GM_LD(uint32_t, ((((uint8_t *)t152) + 72) + 8));
                                    uint32_t t154 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 8));
                                    uint8_t t155 = (t153 < t154);
                                    if (!t155) {
                                        goto gm_lb29;
                                    }
                                    {
                                        void * t156 = (void *)((uint8_t *)&F.l20);
                                        gm_b16_8 t157;
                                        GM_ST(void *, (uint8_t *)&t157, (void *)(gm_sag54uem03dhc));
                                        GM_ST(uintptr_t, (uint8_t *)&t157 + 8, (uintptr_t)(16));
                                        uint32_t t158 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
                                        uint32_t t159 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
                                        void * t160 = gm_l18;
                                        uint32_t t161 = GM_LD(uint32_t, ((((uint8_t *)t160) + 72) + 4));
                                        gm_tl874t2atnlh3 t162;
                                        GM_ST(uint32_t, ((uint8_t *)&t162 + 0), t158);
                                        GM_ST(uint32_t, ((uint8_t *)&t162 + 4), t159);
                                        GM_ST(uint32_t, ((uint8_t *)&t162 + 8), t161);
                                        gm_b16_8 t163;
                                        GM_ST(void *, (uint8_t *)&t163, (void *)(gm_sr4qbrk6tlgaa));
                                        GM_ST(uintptr_t, (uint8_t *)&t163 + 8, (uintptr_t)(0));
                                        gm_tbgd14esf0jvi t164;
                                        GM_ST(uint32_t, (uint8_t *)&t164 + 12, 0);
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t164 + 0), t162);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t164 + 16), t163);
                                        uint32_t t165 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
                                        void * t166 = gm_l18;
                                        uint32_t t167 = GM_LD(uint32_t, ((((uint8_t *)t166) + 72) + 8));
                                        uint32_t t168 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 8));
                                        gm_tl874t2atnlh3 t169;
                                        GM_ST(uint32_t, ((uint8_t *)&t169 + 0), t165);
                                        GM_ST(uint32_t, ((uint8_t *)&t169 + 4), t167);
                                        GM_ST(uint32_t, ((uint8_t *)&t169 + 8), t168);
                                        gm_b16_8 t170;
                                        GM_ST(void *, (uint8_t *)&t170, (void *)(gm_sr4qbrk6tlgaa));
                                        GM_ST(uintptr_t, (uint8_t *)&t170 + 8, (uintptr_t)(0));
                                        gm_tbgd14esf0jvi t171;
                                        GM_ST(uint32_t, (uint8_t *)&t171 + 12, 0);
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t171 + 0), t169);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t171 + 16), t170);
                                        gm_t0vh9i8m50f41 t172;
                                        GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&t172 + 0), t164);
                                        GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&t172 + 32), t171);
                                        F.l21 = t172;
                                        void * t173 = (void *)((uint8_t *)&F.l21);
                                        uint64_t t174 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                                        gm_b16_8 t175;
                                        GM_ST(void *, (uint8_t *)&t175, (void *)(((uint8_t *)t173 + (uintptr_t)((uint64_t)0ULL) * 32)));
                                        GM_ST(uintptr_t, (uint8_t *)&t175 + 8, (uintptr_t)(t174));
                                        gm_b0_1 t176 = gm_f_add_fix_edits_em0b48a((void *)NULL, cx, NULL, t156, t157, t175);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb28;
                                }
gm_lb29:;
                            }
gm_lb28:;
                            {
                                void * t177 = gm_l0;
                                void * t178 = GM_LD(void *, (((uint8_t *)t177) + 384));
                                gm_b0_1 t179 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t178, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l20)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            F.ret = GM_ZERO(gm_b0_1);
                            goto gm_fret;
                        }
gm_lb21:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 421, 5);
                    }
gm_lb20:;
                }
gm_lb19:;
                uint64_t t180 = gm_l15;
                uint64_t r181; bool o182 = __builtin_add_overflow(t180, ((uint64_t)1ULL), &r181);
                uint64_t t183 = r181;
                gm_l15 = t183;
            }
        }
gm_lb17:;
    }
    {
        void * t184 = gm_l5;
        uint32_t t185 = gm_l2;
        gm_b16_8 t186 = gm_f_param_name_rbnop5l(t184, t185);
        gm_l22 = t186;
        void * t187 = gm_l1;
        gm_b16_8 t188 = GM_LD(gm_b16_8, ((uint8_t *)t187));
        gm_b16_8 t189 = gm_l22;
        gm_t6j6smj7qoctu t190;
        GM_ST(gm_b16_8, ((uint8_t *)&t190 + 0), t188);
        GM_ST(gm_b16_8, ((uint8_t *)&t190 + 16), t189);
        gm_b16_8 t191 = gm_f_format_vns89mr((void *)NULL, cx, NULL, &t190);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t192 = GM_LD(gm_b16_8, ((uint8_t *)&t191));
        gm_l23 = t192;
        void * t193 = gm_l1;
        gm_b16_8 t194 = GM_LD(gm_b16_8, (((uint8_t *)t193) + 40));
        gm_b16_8 t195 = GM_LD(gm_b16_8, ((uint8_t *)&t194));
        gm_l24 = t195;
        gm_l25 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t196 = gm_l25;
                uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                uint8_t t198 = (t196 < t197);
                if (!t198) {
                    goto gm_lb30;
                }
                {
                    {
                        uint64_t t199 = gm_l25;
                        void * t200 = GM_LD(void *, ((uint8_t *)&gm_l24));
                        uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                        uint64_t t202 = gm_l25;
                        gm_t5v0c8ia6a5mo t203 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t200) + (uintptr_t)t202 * 56));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l43 + 0), t199);
                        GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l43 + 8), t203);
                    }
                    {
                        {
                            uint64_t t204 = GM_LD(uint64_t, ((uint8_t *)&gm_l43));
                            gm_l26 = t204;
                            memmove(((uint8_t *)&F.l27), (((uint8_t *)&gm_l43) + 8), 56);
                            gm_t9805qtonbsag t205 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)&F.l27) + 40));
                            uint32_t t206 = gm_l2;
                            gm_t9805qtonbsag t207;
                            GM_ST(uint8_t, (uint8_t *)&t207 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t207 + 6, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t207), t206);
                            ((uint8_t *)&t207)[4] = 1;
                            uint8_t t208 = (!gm_eqkricceou4u(((uint8_t *)&t205), ((uint8_t *)&t207)));
                            if (t208) {
                                goto gm_lb32;
                            }
                            void * t209 = gm_l0;
                            void * t210 = GM_LD(void *, (((uint8_t *)t209) + 384));
                            void * t211 = gm_l1;
                            uint64_t t212 = gm_l26;
                            uint8_t t213 = gm_f_inferable_param_f80lrdi(t210, t211, t212);
                            if (t213) {
                                void * t214 = gm_l1;
                                gm_b16_8 t215 = GM_LD(gm_b16_8, ((uint8_t *)t214));
                                gm_b16_8 t216 = gm_l22;
                                gm_t6j6smj7qoctu t217;
                                GM_ST(gm_b16_8, ((uint8_t *)&t217 + 0), t215);
                                GM_ST(gm_b16_8, ((uint8_t *)&t217 + 16), t216);
                                gm_b16_8 t218 = gm_f_format_9n2qn66((void *)NULL, cx, NULL, &t217);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t219 = GM_LD(gm_b16_8, ((uint8_t *)&t218));
                                gm_l23 = t219;
                            }
                            goto gm_lb30;
                        }
gm_lb34:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 437, 5);
                    }
gm_lb33:;
                }
gm_lb32:;
                uint64_t t220 = gm_l25;
                uint64_t r221; bool o222 = __builtin_add_overflow(t220, ((uint64_t)1ULL), &r221);
                uint64_t t223 = r221;
                gm_l25 = t223;
            }
        }
gm_lb30:;
        void * t224 = gm_l0;
        gm_tl874t2atnlh3 t225 = gm_l4;
        gm_b16_8 t226 = gm_l22;
        gm_b16_8 t227 = gm_l23;
        gm_b16_8 t228 = gm_l13;
        gm_tfeab279c16rr t229;
        GM_ST(gm_b16_8, ((uint8_t *)&t229 + 0), t226);
        GM_ST(gm_b16_8, ((uint8_t *)&t229 + 16), t227);
        GM_ST(gm_b16_8, ((uint8_t *)&t229 + 32), t228);
        gm_b16_8 t230 = gm_f_format_obibpjh((void *)NULL, cx, NULL, &t229);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t231 = GM_LD(gm_b16_8, ((uint8_t *)&t230));
        gm_b0_1 t232 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t224, t225, t231);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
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
inline __attribute__((aligned(4))) uint8_t gm_f_same_int_value_ngrqsok(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_same_int_value_ngrqsok F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* a */
    gm_t88rcucg1b7uk gm_l2; /* b */
    gm_t428ue2u3hf5g gm_l3; /* x */
    gm_t428ue2u3hf5g gm_l4; /* y */
    GM_STACK_CHECK(&F, 437u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l7;
    gm_t53at80pfdus3 gm_l8;
    uint8_t gm_l9;
    gm_t53at80pfdus3 gm_l10;
    gm_thrdpodrs8pgt gm_l11;
    gm_thrdpodrs8pgt gm_l12;
    {
        {
            {
                void * t6 = gm_l0;
                void * t7 = (void *)(((uint8_t *)t6) + 8);
                gm_t88rcucg1b7uk t8 = gm_l1;
                gm_f_kind_jcnt4hm((void *)&gm_l8, t7, GM_CONV(gm_csguankko4lmhd, t8));
            }
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)21ULL));
            if (!t10) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l3), (((uint8_t *)&gm_l8) + 8), 32);
            }
            {
                {
                    {
                        void * t11 = gm_l0;
                        void * t12 = (void *)(((uint8_t *)t11) + 8);
                        gm_t88rcucg1b7uk t13 = gm_l2;
                        gm_f_kind_jcnt4hm((void *)&gm_l10, t12, GM_CONV(gm_csguankko4lmhd, t13));
                    }
                    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                    uint8_t t15 = (uint8_t)(t14 == ((uint8_t)21ULL));
                    if (!t15) {
                        goto gm_lb4;
                    }
                    {
                        memmove(((uint8_t *)&gm_l4), (((uint8_t *)&gm_l10) + 8), 32);
                    }
                    {
                        void * t16 = gm_l0;
                        gm_t428ue2u3hf5g t17 = GM_LD(gm_t428ue2u3hf5g, ((uint8_t *)&gm_l3));
                        gm_f_key_int_pqscuvn((void *)&gm_l11, (void *)NULL, cx, NULL, t16, &t17);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l11))[48] != 0);
                    if (t18) {
                        memmove(((uint8_t *)&F.l5), ((uint8_t *)&gm_l11), 48);
                    } else {
                        F.ret = ((uint8_t)0);
                        goto gm_fret;
                    }
                    {
                        void * t19 = gm_l0;
                        gm_t428ue2u3hf5g t20 = GM_LD(gm_t428ue2u3hf5g, ((uint8_t *)&gm_l4));
                        gm_f_key_int_pqscuvn((void *)&gm_l12, (void *)NULL, cx, NULL, t19, &t20);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l12))[48] != 0);
                    if (t21) {
                        memmove(((uint8_t *)&F.l6), ((uint8_t *)&gm_l12), 48);
                    } else {
                        F.ret = ((uint8_t)0);
                        goto gm_fret;
                    }
                    {
                        uint8_t t22 = gm_f_eq_60fjn21(&(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l5)), &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l6)));
                        F.ret = t22;
                        goto gm_fret;
                    }
                    gm_l9 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb4:;
                F.ret = ((uint8_t)0);
                goto gm_fret;
                gm_l9 = ((uint8_t)0);
            }
gm_lb3:;
            uint8_t t23 = gm_l9;
            gm_l7 = t23;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l7 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t24 = gm_l7;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_bind_nsjnlvq(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_set_bind_nsjnlvq F;
    void * gm_l0; /* binds */
    uint32_t gm_l1; /* p */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK(&F, 198u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = ((uint64_t)0ULL);
    void * t7 = gm_l0;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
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
                        void * t14 = GM_LD(void *, ((uint8_t *)t13));
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t13) + 8));
                        uint64_t t16 = gm_l5;
                        if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srcrorgjlg51brd, 582, 12);
                        uint32_t t17 = GM_LD(uint32_t, (((uint8_t *)t14) + (uintptr_t)t16 * 8));
                        uint32_t t18 = gm_l1;
                        uint8_t t19 = ((t17 == t18));
                        if (t19) {
                            void * t20 = gm_l0;
                            void * t21 = GM_LD(void *, ((uint8_t *)t20));
                            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t20) + 8));
                            uint64_t t23 = gm_l5;
                            if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srcrorgjlg51brd, 583, 13);
                            gm_t88rcucg1b7uk t24 = gm_l2;
                            GM_ST(gm_t88rcucg1b7uk, ((((uint8_t *)t21) + (uintptr_t)t23 * 8) + 4), t24);
                            F.ret = GM_ZERO(gm_b0_1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 581, 5);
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
    uint32_t t30 = gm_l1;
    gm_t88rcucg1b7uk t31 = gm_l2;
    gm_tplpbqf3duvn3 t32;
    GM_ST(uint32_t, ((uint8_t *)&t32 + 0), t30);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t32 + 4), t31);
    gm_b0_1 t33 = gm_f_push_h69n5fi((void *)NULL, cx, NULL, t29, t32);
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
__attribute__((aligned(4))) void * gm_f_source_location_nc1oola(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_source_location_nc1oola F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* tys */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    void * gm_l4; /* file */
    gm_tcc1rq4n1avb2 gm_l5; /* lc */
    gm_b16_8 gm_l6; /* function */
    GM_STACK_CHECK(&F, 1021u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tkn42u7na3t81 gm_l8;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_l2 = t4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 384));
    gm_tkn42u7na3t81 t7 = gm_f_source_location_ty_slllard((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t7;
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
    if (t8) {
        gm_t88rcucg1b7uk t9 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l8));
        gm_l3 = t9;
    } else {
        void * t10 = gm_l0;
        gm_tl874t2atnlh3 t11 = gm_l1;
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(gm_s8pjuqfuormq3));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(50));
        gm_b0_1 t13 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t10, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t14 = gm_l0;
        void * t15 = GM_LD(void *, (((uint8_t *)t14) + 384));
        gm_tl874t2atnlh3 t16 = gm_l1;
        void * t17 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t15, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t17;
        goto gm_fret;
    }
    void * t18 = gm_l0;
    void * t19 = GM_LD(void *, (((uint8_t *)t18) + 384));
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    void * t21 = GM_LD(void *, ((uint8_t *)t20));
    uint32_t t22 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    void * t23 = gm_f_file_o15fqku(t21, t22);
    gm_l4 = t23;
    void * t24 = gm_l4;
    uint32_t t25 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_tcc1rq4n1avb2 t26 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t24, t25));
    gm_l5 = t26;
    void * t27 = gm_l0;
    gm_b16_8 t28 = gm_f_location_function_thau9ff(t27);
    gm_l6 = t28;
    {
        gm_trqfvmjtt4sij t29;
        gm_f_list_vp1djv1_2((void *)&t29, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t29;
    }
    {
        void * t30 = (void *)((uint8_t *)&F.l7);
        void * t31 = gm_l2;
        gm_t88rcucg1b7uk t32 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t33 = gm_l4;
        gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)t33));
        gm_tl874t2atnlh3 t35 = gm_l1;
        gm_tmun1frmr8p8u t36;
        memset(&t36, 0, sizeof t36);
        GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)4ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t36 + 8), t34);
        void * t37 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t32, &t36, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t38 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t30, &(*(gm_th7vjdre624ls *)((uint8_t *)t37)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t39 = (void *)((uint8_t *)&F.l7);
        void * t40 = gm_l2;
        gm_t88rcucg1b7uk t41 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t40, ((uint8_t)0), ((uint16_t)32ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t42 = GM_LD(uint32_t, ((uint8_t *)&gm_l5));
        uint64_t t43 = (uint64_t)t42;
        gm_tbci5ospk5nnn t44;
        gm_f_from_u64_ud13q5v((void *)&t44, (void *)NULL, cx, NULL, t43);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t45 = gm_l1;
        gm_tmun1frmr8p8u t46;
        GM_ST(uint8_t, (uint8_t *)&t46 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t46 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t46 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t46 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t46 + 8), t44);
        void * t47 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t41, &t46, t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t48 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t39, &(*(gm_th7vjdre624ls *)((uint8_t *)t47)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t49 = (void *)((uint8_t *)&F.l7);
        void * t50 = gm_l2;
        gm_t88rcucg1b7uk t51 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t50, ((uint8_t)0), ((uint16_t)32ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t52 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 4));
        uint64_t t53 = (uint64_t)t52;
        gm_tbci5ospk5nnn t54;
        gm_f_from_u64_ud13q5v((void *)&t54, (void *)NULL, cx, NULL, t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t55 = gm_l1;
        gm_tmun1frmr8p8u t56;
        GM_ST(uint8_t, (uint8_t *)&t56 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t56 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t56 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t56 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t56 + 8), t54);
        void * t57 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t51, &t56, t55);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t58 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t49, &(*(gm_th7vjdre624ls *)((uint8_t *)t57)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t59 = (void *)((uint8_t *)&F.l7);
        void * t60 = gm_l2;
        gm_t88rcucg1b7uk t61 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t62 = gm_l6;
        gm_tl874t2atnlh3 t63 = gm_l1;
        gm_tmun1frmr8p8u t64;
        memset(&t64, 0, sizeof t64);
        GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)4ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t64 + 8), t62);
        void * t65 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t61, &t64, t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t66 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t59, &(*(gm_th7vjdre624ls *)((uint8_t *)t65)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_t88rcucg1b7uk t67 = gm_l3;
        gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
        gm_tl874t2atnlh3 t69 = gm_l1;
        gm_tmun1frmr8p8u t70;
        memset(&t70, 0, sizeof t70);
        GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)34ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t70 + 8), t68);
        void * t71 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t67, &t70, t69);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t71;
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
inline __attribute__((aligned(4))) uint64_t gm_f_source_position_taggjb0(gm_b16_8 a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_source_position_taggjb0 F;
    gm_b16_8 gm_l0; /* order */
    uint64_t gm_l1; /* i */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* k */
    uint64_t gm_l5; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 250u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t2lqu8jsj511d gm_l6;
    gm_b16_8 t7 = gm_l0;
    gm_l2 = t7;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t8 = gm_l3;
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                uint64_t t11 = gm_l3;
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t14 = gm_l3;
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t12) + (uintptr_t)t14 * 8));
                gm_t2lqu8jsj511d t16;
                GM_ST(uint64_t, ((uint8_t *)&t16 + 0), t11);
                GM_ST(uint64_t, ((uint8_t *)&t16 + 8), t15);
                gm_l6 = t16;
                {
                    {
                        uint64_t t17 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l4 = t17;
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        gm_l5 = t18;
                        uint64_t t19 = gm_l5;
                        uint64_t t20 = gm_l1;
                        uint8_t t21 = ((t19 == t20));
                        if (t21) {
                            uint64_t t22 = gm_l4;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_srcrorgjlg51brd, 534, 28);
                            uint64_t t25 = r23;
                            F.ret = t25;
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 533, 5);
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
    F.ret = ((uint64_t)0ULL);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_span_text_sv6qv18(void * a0, gm_cseahvg8v7p0vs a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_too_many_generic_args_bs99n7s(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_b16_8 a3, gm_b16_8 a4, uint64_t a5, gm_tl874t2atnlh3 a6) {
    struct gm_fr_too_many_generic_args_bs99n7s F;
    void * gm_l0; /* cx */
    void * gm_l1; /* sig */
    uint8_t gm_l2; /* has_receiver */
    gm_b16_8 gm_l3; /* named */
    gm_b16_8 gm_l4; /* positional */
    uint64_t gm_l5; /* ntargets */
    gm_tl874t2atnlh3 gm_l6; /* span */
    gm_b16_8 gm_l7; /* what */
    gm_b16_8 gm_l8; /* msg */
    void * gm_l9; /* first */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    GM_STACK_CHECK(&F, 789u);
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
    gm_tgsvmddj3e85e gm_l14;
    uint8_t t11 = gm_l2;
    if (t11) {
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(gm_s26emr7fhbmjr));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(21));
        gm_l7 = t12;
    } else {
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(0));
        gm_l7 = t13;
    }
    uint64_t t14 = gm_l5;
    gm_b16_8 t15 = gm_l7;
    gm_tf1bjg81u0glv t16;
    GM_ST(uint64_t, ((uint8_t *)&t16 + 0), t14);
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 8), t15);
    gm_b16_8 t17 = gm_f_format_dvcvfgj((void *)NULL, cx, NULL, &t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t17;
    void * t18 = GM_LD(void *, ((uint8_t *)&gm_l4));
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t19, gm_srcrorgjlg51brd, 286, 15);
    void * t20 = (void *)(((uint8_t *)t18) + (uintptr_t)((uint64_t)0ULL) * 96);
    gm_l9 = t20;
    {
        {
            void * t21 = gm_l0;
            void * t22 = gm_l9;
            uint8_t t23 = gm_f_clearly_value_f7icrt5(t21, t22);
            uint8_t t24 = (uint8_t)!t23;
            if (!t24) {
                goto gm_lb2;
            }
            void * t25 = gm_l0;
            void * t26 = gm_l9;
            uint8_t t27 = gm_f_denotes_type_jgfet92((void *)NULL, cx, NULL, t25, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (!t27) {
                goto gm_lb2;
            }
            void * t28 = gm_l1;
            gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)t28) + 40));
            gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&t29));
            gm_l10 = t30;
            gm_l11 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t31 = gm_l11;
                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint8_t t33 = (t31 < t32);
                    if (!t33) {
                        goto gm_lb3;
                    }
                    {
                        {
                            uint64_t t34 = gm_l11;
                            void * t35 = GM_LD(void *, ((uint8_t *)&gm_l10));
                            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint64_t t37 = gm_l11;
                            gm_t5v0c8ia6a5mo t38 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t35) + (uintptr_t)t37 * 56));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l14 + 0), t34);
                            GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l14 + 8), t38);
                        }
                        {
                            {
                                uint64_t t39 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
                                gm_l12 = t39;
                                memmove(((uint8_t *)&F.l13), (((uint8_t *)&gm_l14) + 8), 56);
                                {
                                    {
                                        void * t40 = gm_l0;
                                        void * t41 = GM_LD(void *, (((uint8_t *)t40) + 384));
                                        void * t42 = gm_l1;
                                        uint64_t t43 = gm_l12;
                                        uint8_t t44 = gm_f_inferable_param_f80lrdi(t41, t42, t43);
                                        if (!t44) {
                                            goto gm_lb9;
                                        }
                                        gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                                        gm_b16_8 t46 = gm_l3;
                                        uint8_t t47 = 0;
                                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t46) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t46))) + i * 16, ((uint8_t *)&t45))) { t47 = 1; break; }
                                        uint8_t t48 = (uint8_t)(!t47);
                                        if (!t48) {
                                            goto gm_lb9;
                                        }
                                        gm_b16_8 t49 = gm_l8;
                                        gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                                        void * t51 = gm_l0;
                                        void * t52 = gm_l9;
                                        gm_tl874t2atnlh3 t53 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t52) + 80));
                                        gm_b16_8 t54 = gm_f_span_text_sv6qv18(t51, GM_CONV(gm_cseahvg8v7p0vs, t53));
                                        gm_tfeab279c16rr t55;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t55 + 0), t49);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t55 + 16), t50);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t55 + 32), t54);
                                        gm_b16_8 t56 = gm_f_format_41hm2he((void *)NULL, cx, NULL, &t55);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l8 = t56;
                                        goto gm_lb3;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 288, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t57 = gm_l11;
                    uint64_t r58; bool o59 = __builtin_add_overflow(t57, ((uint64_t)1ULL), &r58);
                    uint64_t t60 = r58;
                    gm_l11 = t60;
                }
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t61 = gm_l0;
    gm_tl874t2atnlh3 t62 = gm_l6;
    gm_b16_8 t63 = gm_l8;
    gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&t63));
    gm_b0_1 t65 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t61, t62, t64);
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
