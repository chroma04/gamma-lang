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
GM_NOINLINE int gm_c_vm_run_j1mlbuk_2329(struct gm_fr_vm_run_j1mlbuk *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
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
extern uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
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
            int64_t r19; bool o20 = __builtin_add_overflow(t17, t18, &r19);
            int64_t t21 = r19;
            gm_l9 = t21;
        } else {
            uint8_t t22 = gm_l0;
            uint8_t t23 = ((t22 == ((uint8_t)1ULL)));
            if (t23) {
                int64_t t24 = gm_l7;
                int64_t t25 = gm_l8;
                int64_t r26; bool o27 = __builtin_sub_overflow(t24, t25, &r26);
                int64_t t28 = r26;
                gm_l11 = t28;
            } else {
                int64_t t29 = gm_l7;
                int64_t t30 = gm_l8;
                int64_t r31; bool o32 = __builtin_mul_overflow(t29, t30, &r31);
                int64_t t33 = r31;
                gm_l11 = t33;
            }
            int64_t t34 = gm_l11;
            gm_l9 = t34;
        }
        {
            {
                uint8_t t35 = gm_l2;
                uint8_t t36 = (uint8_t)!t35;
                if (!t36) {
                    goto gm_lb2;
                }
                int64_t t37 = gm_l9;
                uint64_t t38;
                memset(&t38, 0, sizeof t38); memcpy(&t38, ((uint8_t *)&t37), sizeof t38 < 8 ? sizeof t38 : 8);
                uint32_t t39 = gm_l3;
                int64_t t40 = gm_f_sext_g6f00aa(t38, t39);
                int64_t t41 = gm_l9;
                uint8_t t42 = (!(t40 == t41));
                if (!t42) {
                    goto gm_lb2;
                }
                gm_tf5srh4mp4b3i t43;
                memset(&t43, 0, sizeof t43);
                F.ret = t43;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        int64_t t44 = gm_l9;
        uint64_t t45;
        memset(&t45, 0, sizeof t45); memcpy(&t45, ((uint8_t *)&t44), sizeof t45 < 8 ? sizeof t45 : 8);
        uint64_t t46 = gm_l6;
        uint64_t t47 = (uint64_t)(t45 & t46);
        gm_tf5srh4mp4b3i t48;
        GM_ST(uint8_t, (uint8_t *)&t48 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t48 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t48 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t48), t47);
        ((uint8_t *)&t48)[8] = 1;
        F.ret = t48;
        goto gm_fret;
    }
    uint8_t t49 = gm_l0;
    uint8_t t50 = ((t49 == ((uint8_t)0ULL)));
    if (t50) {
        uint64_t t51 = gm_l4;
        uint64_t t52 = gm_l5;
        uint64_t r53; bool o54 = __builtin_add_overflow(t51, t52, &r53);
        uint64_t t55 = r53;
        gm_l10 = t55;
    } else {
        uint8_t t56 = gm_l0;
        uint8_t t57 = ((t56 == ((uint8_t)1ULL)));
        if (t57) {
            uint64_t t58 = gm_l4;
            uint64_t t59 = gm_l5;
            uint64_t r60; bool o61 = __builtin_sub_overflow(t58, t59, &r60);
            uint64_t t62 = r60;
            gm_l12 = t62;
        } else {
            uint64_t t63 = gm_l4;
            uint64_t t64 = gm_l5;
            uint64_t r65; bool o66 = __builtin_mul_overflow(t63, t64, &r65);
            uint64_t t67 = r65;
            gm_l12 = t67;
        }
        uint64_t t68 = gm_l12;
        gm_l10 = t68;
    }
    {
        {
            uint8_t t69 = gm_l2;
            uint8_t t70 = (uint8_t)!t69;
            if (!t70) {
                goto gm_lb4;
            }
            uint8_t t71 = gm_l0;
            uint8_t t72 = ((t71 == ((uint8_t)1ULL)));
            if (t72) {
                uint64_t t73 = gm_l4;
                uint64_t t74 = gm_l5;
                uint8_t t75 = (t73 < t74);
                gm_l13 = t75;
            } else {
                uint64_t t76 = gm_l10;
                uint64_t t77 = gm_l6;
                uint8_t t78 = (t76 > t77);
                gm_l13 = t78;
            }
            uint8_t t79 = gm_l13;
            if (!t79) {
                goto gm_lb4;
            }
            gm_tf5srh4mp4b3i t80;
            memset(&t80, 0, sizeof t80);
            F.ret = t80;
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    uint64_t t81 = gm_l10;
    uint64_t t82 = gm_l6;
    uint64_t t83 = (uint64_t)(t81 & t82);
    gm_tf5srh4mp4b3i t84;
    GM_ST(uint8_t, (uint8_t *)&t84 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t84 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t84 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t84), t83);
    ((uint8_t *)&t84)[8] = 1;
    F.ret = t84;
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
    uint64_t r6; bool o7 = __builtin_sub_overflow(t3, t5, &r6);
    if (o7) gm_trap("integer overflow in `-`", gm_src6unagr666v56, 595, 50);
    uint64_t t8 = r6;
    if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_src6unagr666v56, 595, 49);
    uint64_t t9 = (uint64_t)(t8 / ((uint64_t)16ULL));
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
            uint64_t r17; bool o18 = __builtin_add_overflow(t16, ((uint64_t)1ULL), &r17);
            uint64_t t19 = r17;
            gm_l4 = t19;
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
        uint32_t r6; bool o7 = __builtin_sub_overflow(t5, ((uint32_t)1ULL), &r6);
        uint32_t t8 = r6;
        uint64_t t9 = (uint64_t)t8;
        unsigned __int128 n10 = (unsigned __int128)t9;
        if (n10 >= 64) gm_trap_shift((uint64_t)n10, "u64", gm_srch12rfrebvus5, 20, 75);
        uint64_t r11 = (uint64_t)((uint64_t)t4 << (int)n10);
        bool o12 = (uint64_t)(r11 >> (int)n10) != t4;
        uint64_t t13 = r11;
        int64_t t14;
        memset(&t14, 0, sizeof t14); memcpy(&t14, ((uint8_t *)&t13), sizeof t14 < 8 ? sizeof t14 : 8);
        gm_l1 = t14;
    }
    int64_t t15 = gm_l1;
    F.ret = t15;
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
        uint64_t r8 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n7);
        bool o9 = (uint64_t)(r8 >> (int)n7) != ((uint64_t)1ULL);
        uint64_t t10 = r8;
        uint64_t r11; bool o12 = __builtin_sub_overflow(t10, ((uint64_t)1ULL), &r11);
        uint64_t t13 = r11;
        gm_l1 = t13;
    }
    uint64_t t14 = gm_l1;
    F.ret = t14;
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
    uint64_t r5; bool o6 = __builtin_sub_overflow(t2, t4, &r5);
    uint64_t t7 = r5;
    unsigned __int128 n8 = (unsigned __int128)((uint64_t)12ULL);
    if (n8 >= 64) gm_trap_shift((uint64_t)n8, "u64", gm_srcq7ohh8h77bn7, 209, 10);
    uint64_t t9 = (uint64_t)(t7 >> (int)n8);
    gm_l4 = t9;
    uint64_t t10 = gm_l4;
    void * t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)t11) + 8));
    uint64_t t13 = (uint64_t)t12;
    uint8_t t14 = (t10 >= t13);
    if (t14) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    uint64_t t17 = gm_l4;
    uint64_t t18 = gm_f_us_cuv01fp(t17);
    void * t19 = (void *)(((uint8_t *)t16) + (uintptr_t)t18 * 32);
    gm_l5 = t19;
    void * t20 = gm_l5;
    uint8_t t21 = (uint8_t)(GM_LD(void *, ((uint8_t *)t20)) != 0);
    if (t21) {
        void * t22 = GM_LD(void *, ((uint8_t *)t20));
        gm_l6 = t22;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    uint64_t t23 = gm_l1;
    void * t24 = gm_l5;
    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 8));
    uint64_t r26; bool o27 = __builtin_sub_overflow(t23, t25, &r26);
    if (o27) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 213, 12);
    uint64_t t28 = r26;
    gm_l7 = t28;
    uint64_t t29 = gm_l7;
    void * t30 = gm_l5;
    uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)t30) + 16));
    unsigned __int128 n32 = (unsigned __int128)t31;
    if (n32 >= 64) gm_trap_shift((uint64_t)n32, "u64", gm_srcq7ohh8h77bn7, 214, 10);
    uint64_t t33 = (uint64_t)(t29 >> (int)n32);
    gm_l8 = t33;
    void * t34 = gm_l6;
    uint64_t t35 = gm_l8;
    uint64_t t36 = gm_f_us_cuv01fp(t35);
    void * t37 = (void *)(((uint8_t *)t34) + (uintptr_t)t36 * 24);
    gm_l9 = t37;
    uint64_t t38 = gm_l7;
    uint64_t t39 = gm_l8;
    void * t40 = gm_l5;
    uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)t40) + 16));
    unsigned __int128 n42 = (unsigned __int128)t41;
    if (n42 >= 64) gm_trap_shift((uint64_t)n42, "u64", gm_srcq7ohh8h77bn7, 216, 19);
    uint64_t r43 = (uint64_t)((uint64_t)t39 << (int)n42);
    bool o44 = (uint64_t)(r43 >> (int)n42) != t39;
    if (o44) gm_trap("integer overflow in `<<`", gm_srcq7ohh8h77bn7, 216, 19);
    uint64_t t45 = r43;
    uint64_t r46; bool o47 = __builtin_sub_overflow(t38, t45, &r46);
    if (o47) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 216, 12);
    uint64_t t48 = r46;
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
        uint64_t r61; bool o62 = __builtin_sub_overflow(t59, t60, &r61);
        if (o62) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 217, 44);
        uint64_t t63 = r61;
        uint8_t t64 = (t57 > t63);
        gm_l12 = t64;
    }
    uint8_t t65 = gm_l12;
    if (t65) {
        gm_l11 = ((uint8_t)1);
    } else {
        uint8_t t66 = gm_l3;
        if (t66) {
            void * t67 = gm_l9;
            uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)t67) + 18));
            uint8_t t69 = (uint8_t)!t68;
            gm_l14 = t69;
        } else {
            gm_l14 = ((uint8_t)0);
        }
        uint8_t t70 = gm_l14;
        gm_l11 = t70;
    }
    uint8_t t71 = gm_l11;
    if (t71) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t72 = gm_l9;
    void * t73 = GM_LD(void *, ((uint8_t *)t72));
    uint64_t t74 = gm_l10;
    uint64_t t75 = gm_f_us_cuv01fp(t74);
    void * t76 = (void *)(((uint8_t *)t73) + (uintptr_t)t75 * 1);
    void * t77 = t76;
    F.ret = t77;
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
    uint32_t r11; bool o12 = __builtin_sub_overflow(t10, ((uint32_t)1ULL), &r11);
    uint32_t t13 = r11;
    GM_ST(uint32_t, (((uint8_t *)t8) + 672), t13);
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
    uint64_t r4; bool o5 = __builtin_sub_overflow(t3, ((uint64_t)1ULL), &r4);
    if (o5) gm_trap("integer overflow in `-`", gm_src6unagr666v56, 312, 16);
    uint64_t t6 = r4;
    uint64_t t7 = (uint64_t)(t2 & t6);
    uint8_t t8 = (!(t7 == ((uint64_t)0ULL)));
    if (t8) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t9 = gm_l0;
    void * t10 = (void *)(((uint8_t *)t9) + 112);
    uint64_t t11 = gm_l1;
    uint64_t t12 = gm_l2;
    uint8_t t13 = gm_l4;
    void * t14 = gm_f_view_qalkbv1(t10, t11, t12, t13);
    F.ret = t14;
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
GM_NOINLINE int gm_c_vm_run_j1mlbuk_2329(struct gm_fr_vm_run_j1mlbuk *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    uint8_t t2330 = F.l11;
    if (t2330) {
        return 1;
    }
    void * t2331 = F.l7;
    void * t2332 = F.l9;
    uint64_t t2333 = gm_f_bc_pc_vubo137(t2331, t2332);
    F.l8 = t2333;
    F.l55 = ((uint64_t)0ULL);
    void * t2334 = F.l7;
    uint64_t t2335 = F.l8;
    gm_t9qkh0rsooc8d t2336 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t2334) + (uintptr_t)t2335 * 16));
    uint8_t t2337 = GM_LD(uint8_t, (((uint8_t *)&t2336) + 0));
    uint8_t t2338 = (uint8_t)((t2337 == ((uint8_t)1ULL)));
    gm_t9qkh0rsooc8d t2339;
    GM_ST(uint8_t, ((uint8_t *)&t2339 + 0), ((uint8_t)1ULL));
    if (t2338) {
        void * t2340 = F.l5;
        uint8_t t2341 = (uint8_t)(GM_LD(void *, (((uint8_t *)t2340) + 40)) != 0);
        if (t2341) {
            void * t2342 = GM_LD(void *, (((uint8_t *)t2340) + 40));
            F.l56 = t2342;
        } else {
            void * t2343 = F.l0;
            gm_tl874t2atnlh3 t2344 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
            gm_b16_8 t2345;
            GM_ST(void *, (uint8_t *)&t2345, (void *)(gm_s588gr73ph5f5));
            GM_ST(uintptr_t, (uint8_t *)&t2345 + 8, (uintptr_t)(44));
            gm_t76123gfet73g t2346;
            gm_f_trap_qh84l9d((void *)&t2346, (void *)NULL, cx, NULL, t2343, t2344, t2345);
            if (gm_unw.kind) {
                return 2;
            }
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2346);
            return 3;
        }
        void * t2347 = F.l56;
        void * t2348 = F.l5;
        uint32_t t2349 = GM_LD(uint32_t, (((uint8_t *)t2348) + 48));
        gm_tbl8il92l97ut t2350;
        GM_ST(uint32_t, (uint8_t *)&t2350 + 12, 0);
        GM_ST(void *, ((uint8_t *)&t2350 + 0), t2347);
        GM_ST(uint32_t, ((uint8_t *)&t2350 + 8), t2349);
        F.l57 = t2350;
        void * t2351 = F.l0;
        void * t2352 = (void *)((uint8_t *)&F.l57);
        void * t2353 = F.l5;
        void * t2354 = GM_LD(void *, (((uint8_t *)t2353) + 8));
        void * t2355 = F.l6;
        uint64_t t2356 = F.l8;
        gm_f_vm_framed_2rvc146((void *)&F.l58, (void *)NULL, cx, NULL, t2351, t2352, t2354, t2355, t2356);
        if (gm_unw.kind) {
            return 2;
        }
        void * t2357 = F.l5;
        uint32_t t2358 = GM_LD(uint32_t, (((uint8_t *)&F.l57) + 8));
        GM_ST(uint32_t, (((uint8_t *)t2357) + 48), t2358);
        uint8_t t2359 = (uint8_t)!((((uint8_t *)&F.l58))[0] != 0);
        if (t2359) {
            uint64_t t2360 = GM_LD(uint64_t, (((uint8_t *)&F.l58) + 8));
            F.l124 = t2360;
        } else {
            {
                memmove(((uint8_t *)&F.l59), (((uint8_t *)&F.l58) + 8), 24);
            }
            {
                void * t2361 = F.l0;
                void * t2362 = F.l5;
                gm_t76123gfet73g t2363 = GM_LD(gm_t76123gfet73g, ((uint8_t *)&F.l59));
                gm_f_vm_raise_ukgt13n((void *)&F.l125, (void *)NULL, cx, NULL, t2361, t2362, &t2363);
                if (gm_unw.kind) {
                    return 2;
                }
            }
            uint8_t t2364 = (uint8_t)!((((uint8_t *)&F.l125))[0] != 0);
            if (t2364) {
            } else {
                gm_t76123gfet73g t2365 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&F.l125) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2365);
                return 3;
            }
            void * t2366 = GM_LD(void *, (((uint8_t *)&F.l125) + 8));
            F.l5 = t2366;
            void * t2367 = F.l5;
            uint64_t t2368 = GM_LD(uint64_t, (((uint8_t *)t2367) + 56));
            F.l124 = t2368;
        }
        uint64_t t2369 = F.l124;
        F.l55 = t2369;
    } else {
        void * t2370 = F.l0;
        void * t2371 = F.l5;
        uint32_t t2372 = GM_LD(uint32_t, (((uint8_t *)t2371) + 48));
        void * t2373 = F.l5;
        void * t2374 = GM_LD(void *, (((uint8_t *)t2373) + 8));
        void * t2375 = F.l6;
        uint64_t t2376 = F.l8;
        void * t2377 = F.l5;
        gm_b16_8 t2378 = GM_LD(gm_b16_8, (((uint8_t *)t2377) + 24));
        gm_f_vm_free_3sul3fv((void *)&F.l127, (void *)NULL, cx, NULL, t2370, t2372, t2374, t2375, t2376, t2378);
        if (gm_unw.kind) {
            return 2;
        }
        uint8_t t2379 = (uint8_t)!((((uint8_t *)&F.l127))[0] != 0);
        if (t2379) {
            uint64_t t2380 = GM_LD(uint64_t, (((uint8_t *)&F.l127) + 8));
            F.l126 = t2380;
        } else {
            {
                memmove(((uint8_t *)&F.l60), (((uint8_t *)&F.l127) + 8), 24);
            }
            {
                void * t2381 = F.l0;
                void * t2382 = F.l5;
                gm_t76123gfet73g t2383 = GM_LD(gm_t76123gfet73g, ((uint8_t *)&F.l60));
                gm_f_vm_raise_ukgt13n((void *)&F.l128, (void *)NULL, cx, NULL, t2381, t2382, &t2383);
                if (gm_unw.kind) {
                    return 2;
                }
            }
            uint8_t t2384 = (uint8_t)!((((uint8_t *)&F.l128))[0] != 0);
            if (t2384) {
            } else {
                gm_t76123gfet73g t2385 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&F.l128) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2385);
                return 3;
            }
            void * t2386 = GM_LD(void *, (((uint8_t *)&F.l128) + 8));
            F.l5 = t2386;
            void * t2387 = F.l5;
            uint64_t t2388 = GM_LD(uint64_t, (((uint8_t *)t2387) + 56));
            F.l126 = t2388;
        }
        uint64_t t2389 = F.l126;
        F.l55 = t2389;
    }
    uint64_t t2390 = F.l55;
    uint8_t t2391 = ((t2390 == ((uint64_t)18446744073709551615ULL)));
    if (t2391) {
        void * t2392 = F.l5;
        {
            {
                uint8_t t2393 = (uint8_t)(GM_LD(void *, ((uint8_t *)t2392)) != 0);
                if (t2393) {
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
        uint8_t t2394 = F.l129;
        if (t2394) {
            return 1;
        }
        void * t2395 = F.l0;
        void * t2396 = F.l5;
        gm_f_vm_ret_ng182f0((void *)&F.l130, (void *)NULL, cx, NULL, t2395, t2396, ((uint8_t)0), ((uint64_t)0ULL));
        if (gm_unw.kind) {
            return 2;
        }
        uint8_t t2397 = (uint8_t)!((((uint8_t *)&F.l130))[0] != 0);
        if (t2397) {
        } else {
            gm_t76123gfet73g t2398 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&F.l130) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2398);
            return 3;
        }
        void * t2399 = GM_LD(void *, (((uint8_t *)&F.l130) + 8));
        F.l5 = t2399;
        void * t2400 = F.l5;
        uint64_t t2401 = GM_LD(uint64_t, (((uint8_t *)t2400) + 56));
        F.l55 = t2401;
    }
    void * t2402 = F.l5;
    void * t2403 = GM_LD(void *, (((uint8_t *)t2402) + 16));
    F.l6 = t2403;
    void * t2404 = F.l5;
    void * t2405 = GM_LD(void *, (((uint8_t *)t2404) + 8));
    void * t2406 = GM_LD(void *, (((uint8_t *)t2405) + 16));
    F.l7 = t2406;
    void * t2407 = F.l7;
    uint64_t t2408 = F.l55;
    void * t2409 = gm_f_bc_at_91tc4br(t2407, t2408);
    F.l9 = t2409;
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
                                                            uint64_t r201 = (uint64_t)((uint64_t)t199 << (int)n200);
                                                            bool o202 = (uint64_t)(r201 >> (int)n200) != t199;
                                                            uint64_t t203 = r201;
                                                            uint64_t t204 = (uint64_t)(t196 | t203);
                                                            GM_ST(uint64_t, (((uint8_t *)t191) + (uintptr_t)t193 * 8), t204);
                                                            goto gm_lb9;
                                                        }
gm_lb11:;
                                                        {
                                                            uint8_t t205 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t206 = (uint8_t)(t205 == ((uint8_t)4ULL));
                                                            if (!t206) {
                                                                goto gm_lb12;
                                                            }
                                                            void * t207 = F.l6;
                                                            void * t208 = F.l12;
                                                            uint32_t t209 = GM_LD(uint32_t, (((uint8_t *)t208) + 8));
                                                            uint64_t t210 = GM_LD(uint64_t, (((uint8_t *)t207) + (uintptr_t)t209 * 8));
                                                            int64_t t211;
                                                            memset(&t211, 0, sizeof t211); memcpy(&t211, ((uint8_t *)&t210), sizeof t211 < 8 ? sizeof t211 : 8);
                                                            void * t212 = F.l6;
                                                            void * t213 = F.l12;
                                                            uint32_t t214 = GM_LD(uint32_t, (((uint8_t *)t213) + 12));
                                                            uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)t212) + (uintptr_t)t214 * 8));
                                                            int64_t t216;
                                                            memset(&t216, 0, sizeof t216); memcpy(&t216, ((uint8_t *)&t215), sizeof t216 < 8 ? sizeof t216 : 8);
                                                            int64_t r217; bool o218 = __builtin_add_overflow(t211, t216, &r217);
                                                            gm_t913bb735pvt5 t219;
                                                            if (o218) {
                                                            gm_t913bb735pvt5 t220;
                                                            memset(&t220, 0, sizeof t220);
                                                                t219 = t220;
                                                            } else {
                                                            int64_t t221 = r217;
                                                            gm_t913bb735pvt5 t222;
                                                            GM_ST(uint8_t, (uint8_t *)&t222 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t222 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t222 + 12, 0);
                                                            GM_ST(int64_t, ((uint8_t *)&t222), t221);
                                                            ((uint8_t *)&t222)[8] = 1;
                                                                t219 = t222;
                                                            }
                                                            F.l62 = t219;
                                                            uint8_t t223 = (uint8_t)((((uint8_t *)&F.l62))[8] != 0);
                                                            if (t223) {
                                                                int64_t t224 = GM_LD(int64_t, ((uint8_t *)&F.l62));
                                                                F.l13 = t224;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t225 = F.l6;
                                                            void * t226 = F.l12;
                                                            uint32_t t227 = GM_LD(uint32_t, (((uint8_t *)t226) + 4));
                                                            int64_t t228 = F.l13;
                                                            uint64_t t229;
                                                            memset(&t229, 0, sizeof t229); memcpy(&t229, ((uint8_t *)&t228), sizeof t229 < 8 ? sizeof t229 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t225) + (uintptr_t)t227 * 8), t229);
                                                            goto gm_lb9;
                                                        }
gm_lb12:;
                                                        {
                                                            uint8_t t230 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t231 = (uint8_t)(t230 == ((uint8_t)5ULL));
                                                            if (!t231) {
                                                                goto gm_lb13;
                                                            }
                                                            void * t232 = F.l6;
                                                            void * t233 = F.l12;
                                                            uint32_t t234 = GM_LD(uint32_t, (((uint8_t *)t233) + 8));
                                                            uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)t232) + (uintptr_t)t234 * 8));
                                                            int64_t t236;
                                                            memset(&t236, 0, sizeof t236); memcpy(&t236, ((uint8_t *)&t235), sizeof t236 < 8 ? sizeof t236 : 8);
                                                            void * t237 = F.l6;
                                                            void * t238 = F.l12;
                                                            uint32_t t239 = GM_LD(uint32_t, (((uint8_t *)t238) + 12));
                                                            uint64_t t240 = GM_LD(uint64_t, (((uint8_t *)t237) + (uintptr_t)t239 * 8));
                                                            int64_t t241;
                                                            memset(&t241, 0, sizeof t241); memcpy(&t241, ((uint8_t *)&t240), sizeof t241 < 8 ? sizeof t241 : 8);
                                                            int64_t r242; bool o243 = __builtin_sub_overflow(t236, t241, &r242);
                                                            gm_t913bb735pvt5 t244;
                                                            if (o243) {
                                                            gm_t913bb735pvt5 t245;
                                                            memset(&t245, 0, sizeof t245);
                                                                t244 = t245;
                                                            } else {
                                                            int64_t t246 = r242;
                                                            gm_t913bb735pvt5 t247;
                                                            GM_ST(uint8_t, (uint8_t *)&t247 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t247 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t247 + 12, 0);
                                                            GM_ST(int64_t, ((uint8_t *)&t247), t246);
                                                            ((uint8_t *)&t247)[8] = 1;
                                                                t244 = t247;
                                                            }
                                                            F.l63 = t244;
                                                            uint8_t t248 = (uint8_t)((((uint8_t *)&F.l63))[8] != 0);
                                                            if (t248) {
                                                                int64_t t249 = GM_LD(int64_t, ((uint8_t *)&F.l63));
                                                                F.l14 = t249;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t250 = F.l6;
                                                            void * t251 = F.l12;
                                                            uint32_t t252 = GM_LD(uint32_t, (((uint8_t *)t251) + 4));
                                                            int64_t t253 = F.l14;
                                                            uint64_t t254;
                                                            memset(&t254, 0, sizeof t254); memcpy(&t254, ((uint8_t *)&t253), sizeof t254 < 8 ? sizeof t254 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t250) + (uintptr_t)t252 * 8), t254);
                                                            goto gm_lb9;
                                                        }
gm_lb13:;
                                                        {
                                                            uint8_t t255 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t256 = (uint8_t)(t255 == ((uint8_t)6ULL));
                                                            if (!t256) {
                                                                goto gm_lb14;
                                                            }
                                                            void * t257 = F.l6;
                                                            void * t258 = F.l12;
                                                            uint32_t t259 = GM_LD(uint32_t, (((uint8_t *)t258) + 8));
                                                            uint64_t t260 = GM_LD(uint64_t, (((uint8_t *)t257) + (uintptr_t)t259 * 8));
                                                            int64_t t261;
                                                            memset(&t261, 0, sizeof t261); memcpy(&t261, ((uint8_t *)&t260), sizeof t261 < 8 ? sizeof t261 : 8);
                                                            void * t262 = F.l6;
                                                            void * t263 = F.l12;
                                                            uint32_t t264 = GM_LD(uint32_t, (((uint8_t *)t263) + 12));
                                                            uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)t262) + (uintptr_t)t264 * 8));
                                                            int64_t t266;
                                                            memset(&t266, 0, sizeof t266); memcpy(&t266, ((uint8_t *)&t265), sizeof t266 < 8 ? sizeof t266 : 8);
                                                            int64_t r267; bool o268 = __builtin_mul_overflow(t261, t266, &r267);
                                                            gm_t913bb735pvt5 t269;
                                                            if (o268) {
                                                            gm_t913bb735pvt5 t270;
                                                            memset(&t270, 0, sizeof t270);
                                                                t269 = t270;
                                                            } else {
                                                            int64_t t271 = r267;
                                                            gm_t913bb735pvt5 t272;
                                                            GM_ST(uint8_t, (uint8_t *)&t272 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t272 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t272 + 12, 0);
                                                            GM_ST(int64_t, ((uint8_t *)&t272), t271);
                                                            ((uint8_t *)&t272)[8] = 1;
                                                                t269 = t272;
                                                            }
                                                            F.l64 = t269;
                                                            uint8_t t273 = (uint8_t)((((uint8_t *)&F.l64))[8] != 0);
                                                            if (t273) {
                                                                int64_t t274 = GM_LD(int64_t, ((uint8_t *)&F.l64));
                                                                F.l15 = t274;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t275 = F.l6;
                                                            void * t276 = F.l12;
                                                            uint32_t t277 = GM_LD(uint32_t, (((uint8_t *)t276) + 4));
                                                            int64_t t278 = F.l15;
                                                            uint64_t t279;
                                                            memset(&t279, 0, sizeof t279); memcpy(&t279, ((uint8_t *)&t278), sizeof t279 < 8 ? sizeof t279 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t275) + (uintptr_t)t277 * 8), t279);
                                                            goto gm_lb9;
                                                        }
gm_lb14:;
                                                        {
                                                            uint8_t t280 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t281 = (uint8_t)(t280 == ((uint8_t)7ULL));
                                                            if (!t281) {
                                                                goto gm_lb15;
                                                            }
                                                            void * t282 = F.l6;
                                                            void * t283 = F.l12;
                                                            uint32_t t284 = GM_LD(uint32_t, (((uint8_t *)t283) + 4));
                                                            void * t285 = F.l6;
                                                            void * t286 = F.l12;
                                                            uint32_t t287 = GM_LD(uint32_t, (((uint8_t *)t286) + 8));
                                                            uint64_t t288 = GM_LD(uint64_t, (((uint8_t *)t285) + (uintptr_t)t287 * 8));
                                                            void * t289 = F.l6;
                                                            void * t290 = F.l12;
                                                            uint32_t t291 = GM_LD(uint32_t, (((uint8_t *)t290) + 12));
                                                            uint64_t t292 = GM_LD(uint64_t, (((uint8_t *)t289) + (uintptr_t)t291 * 8));
                                                            uint64_t r293; bool o294 = __builtin_add_overflow(t288, t292, &r293);
                                                            gm_tf5srh4mp4b3i t295;
                                                            if (o294) {
                                                            gm_tf5srh4mp4b3i t296;
                                                            memset(&t296, 0, sizeof t296);
                                                                t295 = t296;
                                                            } else {
                                                            uint64_t t297 = r293;
                                                            gm_tf5srh4mp4b3i t298;
                                                            GM_ST(uint8_t, (uint8_t *)&t298 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t298 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t298 + 12, 0);
                                                            GM_ST(uint64_t, ((uint8_t *)&t298), t297);
                                                            ((uint8_t *)&t298)[8] = 1;
                                                                t295 = t298;
                                                            }
                                                            F.l66 = t295;
                                                            uint8_t t299 = (uint8_t)((((uint8_t *)&F.l66))[8] != 0);
                                                            if (t299) {
                                                                uint64_t t300 = GM_LD(uint64_t, ((uint8_t *)&F.l66));
                                                                F.l65 = t300;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t301 = F.l65;
                                                            GM_ST(uint64_t, (((uint8_t *)t282) + (uintptr_t)t284 * 8), t301);
                                                            goto gm_lb9;
                                                        }
gm_lb15:;
                                                        {
                                                            uint8_t t302 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t303 = (uint8_t)(t302 == ((uint8_t)8ULL));
                                                            if (!t303) {
                                                                goto gm_lb16;
                                                            }
                                                            void * t304 = F.l6;
                                                            void * t305 = F.l12;
                                                            uint32_t t306 = GM_LD(uint32_t, (((uint8_t *)t305) + 4));
                                                            void * t307 = F.l6;
                                                            void * t308 = F.l12;
                                                            uint32_t t309 = GM_LD(uint32_t, (((uint8_t *)t308) + 8));
                                                            uint64_t t310 = GM_LD(uint64_t, (((uint8_t *)t307) + (uintptr_t)t309 * 8));
                                                            void * t311 = F.l6;
                                                            void * t312 = F.l12;
                                                            uint32_t t313 = GM_LD(uint32_t, (((uint8_t *)t312) + 12));
                                                            uint64_t t314 = GM_LD(uint64_t, (((uint8_t *)t311) + (uintptr_t)t313 * 8));
                                                            uint64_t r315; bool o316 = __builtin_sub_overflow(t310, t314, &r315);
                                                            gm_tf5srh4mp4b3i t317;
                                                            if (o316) {
                                                            gm_tf5srh4mp4b3i t318;
                                                            memset(&t318, 0, sizeof t318);
                                                                t317 = t318;
                                                            } else {
                                                            uint64_t t319 = r315;
                                                            gm_tf5srh4mp4b3i t320;
                                                            GM_ST(uint8_t, (uint8_t *)&t320 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t320 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t320 + 12, 0);
                                                            GM_ST(uint64_t, ((uint8_t *)&t320), t319);
                                                            ((uint8_t *)&t320)[8] = 1;
                                                                t317 = t320;
                                                            }
                                                            F.l68 = t317;
                                                            uint8_t t321 = (uint8_t)((((uint8_t *)&F.l68))[8] != 0);
                                                            if (t321) {
                                                                uint64_t t322 = GM_LD(uint64_t, ((uint8_t *)&F.l68));
                                                                F.l67 = t322;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t323 = F.l67;
                                                            GM_ST(uint64_t, (((uint8_t *)t304) + (uintptr_t)t306 * 8), t323);
                                                            goto gm_lb9;
                                                        }
gm_lb16:;
                                                        {
                                                            uint8_t t324 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t325 = (uint8_t)(t324 == ((uint8_t)9ULL));
                                                            if (!t325) {
                                                                goto gm_lb17;
                                                            }
                                                            void * t326 = F.l6;
                                                            void * t327 = F.l12;
                                                            uint32_t t328 = GM_LD(uint32_t, (((uint8_t *)t327) + 4));
                                                            void * t329 = F.l6;
                                                            void * t330 = F.l12;
                                                            uint32_t t331 = GM_LD(uint32_t, (((uint8_t *)t330) + 8));
                                                            uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)t329) + (uintptr_t)t331 * 8));
                                                            void * t333 = F.l6;
                                                            void * t334 = F.l12;
                                                            uint32_t t335 = GM_LD(uint32_t, (((uint8_t *)t334) + 12));
                                                            uint64_t t336 = GM_LD(uint64_t, (((uint8_t *)t333) + (uintptr_t)t335 * 8));
                                                            uint64_t r337; bool o338 = __builtin_mul_overflow(t332, t336, &r337);
                                                            gm_tf5srh4mp4b3i t339;
                                                            if (o338) {
                                                            gm_tf5srh4mp4b3i t340;
                                                            memset(&t340, 0, sizeof t340);
                                                                t339 = t340;
                                                            } else {
                                                            uint64_t t341 = r337;
                                                            gm_tf5srh4mp4b3i t342;
                                                            GM_ST(uint8_t, (uint8_t *)&t342 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t342 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t342 + 12, 0);
                                                            GM_ST(uint64_t, ((uint8_t *)&t342), t341);
                                                            ((uint8_t *)&t342)[8] = 1;
                                                                t339 = t342;
                                                            }
                                                            F.l70 = t339;
                                                            uint8_t t343 = (uint8_t)((((uint8_t *)&F.l70))[8] != 0);
                                                            if (t343) {
                                                                uint64_t t344 = GM_LD(uint64_t, ((uint8_t *)&F.l70));
                                                                F.l69 = t344;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t345 = F.l69;
                                                            GM_ST(uint64_t, (((uint8_t *)t326) + (uintptr_t)t328 * 8), t345);
                                                            goto gm_lb9;
                                                        }
gm_lb17:;
                                                        {
                                                            uint8_t t346 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t347 = (uint8_t)(t346 == ((uint8_t)10ULL));
                                                            if (!t347) {
                                                                goto gm_lb18;
                                                            }
                                                            void * t348 = F.l6;
                                                            void * t349 = F.l12;
                                                            uint32_t t350 = GM_LD(uint32_t, (((uint8_t *)t349) + 4));
                                                            void * t351 = F.l6;
                                                            void * t352 = F.l12;
                                                            uint32_t t353 = GM_LD(uint32_t, (((uint8_t *)t352) + 8));
                                                            uint64_t t354 = GM_LD(uint64_t, (((uint8_t *)t351) + (uintptr_t)t353 * 8));
                                                            void * t355 = F.l6;
                                                            void * t356 = F.l12;
                                                            uint32_t t357 = GM_LD(uint32_t, (((uint8_t *)t356) + 12));
                                                            uint64_t t358 = GM_LD(uint64_t, (((uint8_t *)t355) + (uintptr_t)t357 * 8));
                                                            uint64_t r359; bool o360 = __builtin_add_overflow(t354, t358, &r359);
                                                            uint64_t t361 = r359;
                                                            GM_ST(uint64_t, (((uint8_t *)t348) + (uintptr_t)t350 * 8), t361);
                                                            goto gm_lb9;
                                                        }
gm_lb18:;
                                                        {
                                                            uint8_t t362 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t363 = (uint8_t)(t362 == ((uint8_t)11ULL));
                                                            if (!t363) {
                                                                goto gm_lb19;
                                                            }
                                                            void * t364 = F.l6;
                                                            void * t365 = F.l12;
                                                            uint32_t t366 = GM_LD(uint32_t, (((uint8_t *)t365) + 4));
                                                            void * t367 = F.l6;
                                                            void * t368 = F.l12;
                                                            uint32_t t369 = GM_LD(uint32_t, (((uint8_t *)t368) + 8));
                                                            uint64_t t370 = GM_LD(uint64_t, (((uint8_t *)t367) + (uintptr_t)t369 * 8));
                                                            void * t371 = F.l6;
                                                            void * t372 = F.l12;
                                                            uint32_t t373 = GM_LD(uint32_t, (((uint8_t *)t372) + 12));
                                                            uint64_t t374 = GM_LD(uint64_t, (((uint8_t *)t371) + (uintptr_t)t373 * 8));
                                                            uint64_t r375; bool o376 = __builtin_sub_overflow(t370, t374, &r375);
                                                            uint64_t t377 = r375;
                                                            GM_ST(uint64_t, (((uint8_t *)t364) + (uintptr_t)t366 * 8), t377);
                                                            goto gm_lb9;
                                                        }
gm_lb19:;
                                                        {
                                                            uint8_t t378 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t379 = (uint8_t)(t378 == ((uint8_t)12ULL));
                                                            if (!t379) {
                                                                goto gm_lb20;
                                                            }
                                                            void * t380 = F.l6;
                                                            void * t381 = F.l12;
                                                            uint32_t t382 = GM_LD(uint32_t, (((uint8_t *)t381) + 4));
                                                            void * t383 = F.l6;
                                                            void * t384 = F.l12;
                                                            uint32_t t385 = GM_LD(uint32_t, (((uint8_t *)t384) + 8));
                                                            uint64_t t386 = GM_LD(uint64_t, (((uint8_t *)t383) + (uintptr_t)t385 * 8));
                                                            void * t387 = F.l6;
                                                            void * t388 = F.l12;
                                                            uint32_t t389 = GM_LD(uint32_t, (((uint8_t *)t388) + 12));
                                                            uint64_t t390 = GM_LD(uint64_t, (((uint8_t *)t387) + (uintptr_t)t389 * 8));
                                                            uint64_t r391; bool o392 = __builtin_mul_overflow(t386, t390, &r391);
                                                            uint64_t t393 = r391;
                                                            GM_ST(uint64_t, (((uint8_t *)t380) + (uintptr_t)t382 * 8), t393);
                                                            goto gm_lb9;
                                                        }
gm_lb20:;
                                                        {
                                                            uint8_t t394 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t395 = (uint8_t)(t394 == ((uint8_t)13ULL));
                                                            if (!t395) {
                                                                goto gm_lb21;
                                                            }
                                                            void * t396 = F.l6;
                                                            void * t397 = F.l12;
                                                            uint32_t t398 = GM_LD(uint32_t, (((uint8_t *)t397) + 4));
                                                            void * t399 = F.l12;
                                                            uint16_t t400 = GM_LD(uint16_t, (((uint8_t *)t399) + 2));
                                                            uint32_t t401 = (uint32_t)t400;
                                                            void * t402 = F.l6;
                                                            void * t403 = F.l12;
                                                            uint32_t t404 = GM_LD(uint32_t, (((uint8_t *)t403) + 8));
                                                            uint64_t t405 = GM_LD(uint64_t, (((uint8_t *)t402) + (uintptr_t)t404 * 8));
                                                            void * t406 = F.l6;
                                                            void * t407 = F.l12;
                                                            uint32_t t408 = GM_LD(uint32_t, (((uint8_t *)t407) + 12));
                                                            uint64_t t409 = GM_LD(uint64_t, (((uint8_t *)t406) + (uintptr_t)t408 * 8));
                                                            gm_tf5srh4mp4b3i t410 = gm_f_arith32_nhlqegp(((uint8_t)0ULL), ((uint8_t)1), ((uint8_t)0), t401, t405, t409);
                                                            F.l72 = t410;
                                                            uint8_t t411 = (uint8_t)((((uint8_t *)&F.l72))[8] != 0);
                                                            if (t411) {
                                                                uint64_t t412 = GM_LD(uint64_t, ((uint8_t *)&F.l72));
                                                                F.l71 = t412;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t413 = F.l71;
                                                            GM_ST(uint64_t, (((uint8_t *)t396) + (uintptr_t)t398 * 8), t413);
                                                            goto gm_lb9;
                                                        }
gm_lb21:;
                                                        {
                                                            uint8_t t414 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t415 = (uint8_t)(t414 == ((uint8_t)14ULL));
                                                            if (!t415) {
                                                                goto gm_lb22;
                                                            }
                                                            void * t416 = F.l6;
                                                            void * t417 = F.l12;
                                                            uint32_t t418 = GM_LD(uint32_t, (((uint8_t *)t417) + 4));
                                                            void * t419 = F.l12;
                                                            uint16_t t420 = GM_LD(uint16_t, (((uint8_t *)t419) + 2));
                                                            uint32_t t421 = (uint32_t)t420;
                                                            void * t422 = F.l6;
                                                            void * t423 = F.l12;
                                                            uint32_t t424 = GM_LD(uint32_t, (((uint8_t *)t423) + 8));
                                                            uint64_t t425 = GM_LD(uint64_t, (((uint8_t *)t422) + (uintptr_t)t424 * 8));
                                                            void * t426 = F.l6;
                                                            void * t427 = F.l12;
                                                            uint32_t t428 = GM_LD(uint32_t, (((uint8_t *)t427) + 12));
                                                            uint64_t t429 = GM_LD(uint64_t, (((uint8_t *)t426) + (uintptr_t)t428 * 8));
                                                            gm_tf5srh4mp4b3i t430 = gm_f_arith32_nhlqegp(((uint8_t)1ULL), ((uint8_t)1), ((uint8_t)0), t421, t425, t429);
                                                            F.l74 = t430;
                                                            uint8_t t431 = (uint8_t)((((uint8_t *)&F.l74))[8] != 0);
                                                            if (t431) {
                                                                uint64_t t432 = GM_LD(uint64_t, ((uint8_t *)&F.l74));
                                                                F.l73 = t432;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t433 = F.l73;
                                                            GM_ST(uint64_t, (((uint8_t *)t416) + (uintptr_t)t418 * 8), t433);
                                                            goto gm_lb9;
                                                        }
gm_lb22:;
                                                        {
                                                            uint8_t t434 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t435 = (uint8_t)(t434 == ((uint8_t)15ULL));
                                                            if (!t435) {
                                                                goto gm_lb23;
                                                            }
                                                            void * t436 = F.l6;
                                                            void * t437 = F.l12;
                                                            uint32_t t438 = GM_LD(uint32_t, (((uint8_t *)t437) + 4));
                                                            void * t439 = F.l12;
                                                            uint16_t t440 = GM_LD(uint16_t, (((uint8_t *)t439) + 2));
                                                            uint32_t t441 = (uint32_t)t440;
                                                            void * t442 = F.l6;
                                                            void * t443 = F.l12;
                                                            uint32_t t444 = GM_LD(uint32_t, (((uint8_t *)t443) + 8));
                                                            uint64_t t445 = GM_LD(uint64_t, (((uint8_t *)t442) + (uintptr_t)t444 * 8));
                                                            void * t446 = F.l6;
                                                            void * t447 = F.l12;
                                                            uint32_t t448 = GM_LD(uint32_t, (((uint8_t *)t447) + 12));
                                                            uint64_t t449 = GM_LD(uint64_t, (((uint8_t *)t446) + (uintptr_t)t448 * 8));
                                                            gm_tf5srh4mp4b3i t450 = gm_f_arith32_nhlqegp(((uint8_t)2ULL), ((uint8_t)1), ((uint8_t)0), t441, t445, t449);
                                                            F.l76 = t450;
                                                            uint8_t t451 = (uint8_t)((((uint8_t *)&F.l76))[8] != 0);
                                                            if (t451) {
                                                                uint64_t t452 = GM_LD(uint64_t, ((uint8_t *)&F.l76));
                                                                F.l75 = t452;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t453 = F.l75;
                                                            GM_ST(uint64_t, (((uint8_t *)t436) + (uintptr_t)t438 * 8), t453);
                                                            goto gm_lb9;
                                                        }
gm_lb23:;
                                                        {
                                                            uint8_t t454 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t455 = (uint8_t)(t454 == ((uint8_t)16ULL));
                                                            if (!t455) {
                                                                goto gm_lb24;
                                                            }
                                                            void * t456 = F.l6;
                                                            void * t457 = F.l12;
                                                            uint32_t t458 = GM_LD(uint32_t, (((uint8_t *)t457) + 4));
                                                            void * t459 = F.l12;
                                                            uint16_t t460 = GM_LD(uint16_t, (((uint8_t *)t459) + 2));
                                                            uint32_t t461 = (uint32_t)t460;
                                                            void * t462 = F.l6;
                                                            void * t463 = F.l12;
                                                            uint32_t t464 = GM_LD(uint32_t, (((uint8_t *)t463) + 8));
                                                            uint64_t t465 = GM_LD(uint64_t, (((uint8_t *)t462) + (uintptr_t)t464 * 8));
                                                            void * t466 = F.l6;
                                                            void * t467 = F.l12;
                                                            uint32_t t468 = GM_LD(uint32_t, (((uint8_t *)t467) + 12));
                                                            uint64_t t469 = GM_LD(uint64_t, (((uint8_t *)t466) + (uintptr_t)t468 * 8));
                                                            gm_tf5srh4mp4b3i t470 = gm_f_arith32_nhlqegp(((uint8_t)0ULL), ((uint8_t)0), ((uint8_t)0), t461, t465, t469);
                                                            F.l78 = t470;
                                                            uint8_t t471 = (uint8_t)((((uint8_t *)&F.l78))[8] != 0);
                                                            if (t471) {
                                                                uint64_t t472 = GM_LD(uint64_t, ((uint8_t *)&F.l78));
                                                                F.l77 = t472;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t473 = F.l77;
                                                            GM_ST(uint64_t, (((uint8_t *)t456) + (uintptr_t)t458 * 8), t473);
                                                            goto gm_lb9;
                                                        }
gm_lb24:;
                                                        {
                                                            uint8_t t474 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t475 = (uint8_t)(t474 == ((uint8_t)17ULL));
                                                            if (!t475) {
                                                                goto gm_lb25;
                                                            }
                                                            void * t476 = F.l6;
                                                            void * t477 = F.l12;
                                                            uint32_t t478 = GM_LD(uint32_t, (((uint8_t *)t477) + 4));
                                                            void * t479 = F.l12;
                                                            uint16_t t480 = GM_LD(uint16_t, (((uint8_t *)t479) + 2));
                                                            uint32_t t481 = (uint32_t)t480;
                                                            void * t482 = F.l6;
                                                            void * t483 = F.l12;
                                                            uint32_t t484 = GM_LD(uint32_t, (((uint8_t *)t483) + 8));
                                                            uint64_t t485 = GM_LD(uint64_t, (((uint8_t *)t482) + (uintptr_t)t484 * 8));
                                                            void * t486 = F.l6;
                                                            void * t487 = F.l12;
                                                            uint32_t t488 = GM_LD(uint32_t, (((uint8_t *)t487) + 12));
                                                            uint64_t t489 = GM_LD(uint64_t, (((uint8_t *)t486) + (uintptr_t)t488 * 8));
                                                            gm_tf5srh4mp4b3i t490 = gm_f_arith32_nhlqegp(((uint8_t)1ULL), ((uint8_t)0), ((uint8_t)0), t481, t485, t489);
                                                            F.l80 = t490;
                                                            uint8_t t491 = (uint8_t)((((uint8_t *)&F.l80))[8] != 0);
                                                            if (t491) {
                                                                uint64_t t492 = GM_LD(uint64_t, ((uint8_t *)&F.l80));
                                                                F.l79 = t492;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t493 = F.l79;
                                                            GM_ST(uint64_t, (((uint8_t *)t476) + (uintptr_t)t478 * 8), t493);
                                                            goto gm_lb9;
                                                        }
gm_lb25:;
                                                        {
                                                            uint8_t t494 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t495 = (uint8_t)(t494 == ((uint8_t)18ULL));
                                                            if (!t495) {
                                                                goto gm_lb26;
                                                            }
                                                            void * t496 = F.l6;
                                                            void * t497 = F.l12;
                                                            uint32_t t498 = GM_LD(uint32_t, (((uint8_t *)t497) + 4));
                                                            void * t499 = F.l12;
                                                            uint16_t t500 = GM_LD(uint16_t, (((uint8_t *)t499) + 2));
                                                            uint32_t t501 = (uint32_t)t500;
                                                            void * t502 = F.l6;
                                                            void * t503 = F.l12;
                                                            uint32_t t504 = GM_LD(uint32_t, (((uint8_t *)t503) + 8));
                                                            uint64_t t505 = GM_LD(uint64_t, (((uint8_t *)t502) + (uintptr_t)t504 * 8));
                                                            void * t506 = F.l6;
                                                            void * t507 = F.l12;
                                                            uint32_t t508 = GM_LD(uint32_t, (((uint8_t *)t507) + 12));
                                                            uint64_t t509 = GM_LD(uint64_t, (((uint8_t *)t506) + (uintptr_t)t508 * 8));
                                                            gm_tf5srh4mp4b3i t510 = gm_f_arith32_nhlqegp(((uint8_t)2ULL), ((uint8_t)0), ((uint8_t)0), t501, t505, t509);
                                                            F.l82 = t510;
                                                            uint8_t t511 = (uint8_t)((((uint8_t *)&F.l82))[8] != 0);
                                                            if (t511) {
                                                                uint64_t t512 = GM_LD(uint64_t, ((uint8_t *)&F.l82));
                                                                F.l81 = t512;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t513 = F.l81;
                                                            GM_ST(uint64_t, (((uint8_t *)t496) + (uintptr_t)t498 * 8), t513);
                                                            goto gm_lb9;
                                                        }
gm_lb26:;
                                                        {
                                                            uint8_t t514 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t515 = (uint8_t)(t514 == ((uint8_t)19ULL));
                                                            if (!t515) {
                                                                goto gm_lb27;
                                                            }
                                                            void * t516 = F.l6;
                                                            void * t517 = F.l12;
                                                            uint32_t t518 = GM_LD(uint32_t, (((uint8_t *)t517) + 4));
                                                            void * t519 = F.l6;
                                                            void * t520 = F.l12;
                                                            uint32_t t521 = GM_LD(uint32_t, (((uint8_t *)t520) + 8));
                                                            uint64_t t522 = GM_LD(uint64_t, (((uint8_t *)t519) + (uintptr_t)t521 * 8));
                                                            void * t523 = F.l6;
                                                            void * t524 = F.l12;
                                                            uint32_t t525 = GM_LD(uint32_t, (((uint8_t *)t524) + 12));
                                                            uint64_t t526 = GM_LD(uint64_t, (((uint8_t *)t523) + (uintptr_t)t525 * 8));
                                                            uint64_t r527; bool o528 = __builtin_add_overflow(t522, t526, &r527);
                                                            uint64_t t529 = r527;
                                                            void * t530 = F.l12;
                                                            uint16_t t531 = GM_LD(uint16_t, (((uint8_t *)t530) + 2));
                                                            uint32_t t532 = (uint32_t)t531;
                                                            uint64_t t533 = gm_f_mask64_vvoc1f6(t532);
                                                            uint64_t t534 = (uint64_t)(t529 & t533);
                                                            GM_ST(uint64_t, (((uint8_t *)t516) + (uintptr_t)t518 * 8), t534);
                                                            goto gm_lb9;
                                                        }
gm_lb27:;
                                                        {
                                                            uint8_t t535 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t536 = (uint8_t)(t535 == ((uint8_t)20ULL));
                                                            if (!t536) {
                                                                goto gm_lb28;
                                                            }
                                                            void * t537 = F.l6;
                                                            void * t538 = F.l12;
                                                            uint32_t t539 = GM_LD(uint32_t, (((uint8_t *)t538) + 4));
                                                            void * t540 = F.l6;
                                                            void * t541 = F.l12;
                                                            uint32_t t542 = GM_LD(uint32_t, (((uint8_t *)t541) + 8));
                                                            uint64_t t543 = GM_LD(uint64_t, (((uint8_t *)t540) + (uintptr_t)t542 * 8));
                                                            void * t544 = F.l6;
                                                            void * t545 = F.l12;
                                                            uint32_t t546 = GM_LD(uint32_t, (((uint8_t *)t545) + 12));
                                                            uint64_t t547 = GM_LD(uint64_t, (((uint8_t *)t544) + (uintptr_t)t546 * 8));
                                                            uint64_t r548; bool o549 = __builtin_sub_overflow(t543, t547, &r548);
                                                            uint64_t t550 = r548;
                                                            void * t551 = F.l12;
                                                            uint16_t t552 = GM_LD(uint16_t, (((uint8_t *)t551) + 2));
                                                            uint32_t t553 = (uint32_t)t552;
                                                            uint64_t t554 = gm_f_mask64_vvoc1f6(t553);
                                                            uint64_t t555 = (uint64_t)(t550 & t554);
                                                            GM_ST(uint64_t, (((uint8_t *)t537) + (uintptr_t)t539 * 8), t555);
                                                            goto gm_lb9;
                                                        }
gm_lb28:;
                                                        {
                                                            uint8_t t556 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t557 = (uint8_t)(t556 == ((uint8_t)21ULL));
                                                            if (!t557) {
                                                                goto gm_lb29;
                                                            }
                                                            void * t558 = F.l6;
                                                            void * t559 = F.l12;
                                                            uint32_t t560 = GM_LD(uint32_t, (((uint8_t *)t559) + 4));
                                                            void * t561 = F.l6;
                                                            void * t562 = F.l12;
                                                            uint32_t t563 = GM_LD(uint32_t, (((uint8_t *)t562) + 8));
                                                            uint64_t t564 = GM_LD(uint64_t, (((uint8_t *)t561) + (uintptr_t)t563 * 8));
                                                            void * t565 = F.l6;
                                                            void * t566 = F.l12;
                                                            uint32_t t567 = GM_LD(uint32_t, (((uint8_t *)t566) + 12));
                                                            uint64_t t568 = GM_LD(uint64_t, (((uint8_t *)t565) + (uintptr_t)t567 * 8));
                                                            uint64_t r569; bool o570 = __builtin_mul_overflow(t564, t568, &r569);
                                                            uint64_t t571 = r569;
                                                            void * t572 = F.l12;
                                                            uint16_t t573 = GM_LD(uint16_t, (((uint8_t *)t572) + 2));
                                                            uint32_t t574 = (uint32_t)t573;
                                                            uint64_t t575 = gm_f_mask64_vvoc1f6(t574);
                                                            uint64_t t576 = (uint64_t)(t571 & t575);
                                                            GM_ST(uint64_t, (((uint8_t *)t558) + (uintptr_t)t560 * 8), t576);
                                                            goto gm_lb9;
                                                        }
gm_lb29:;
                                                        {
                                                            uint8_t t577 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t578 = (uint8_t)(t577 == ((uint8_t)22ULL));
                                                            if (!t578) {
                                                                goto gm_lb30;
                                                            }
                                                            void * t579 = F.l6;
                                                            void * t580 = F.l12;
                                                            uint32_t t581 = GM_LD(uint32_t, (((uint8_t *)t580) + 4));
                                                            void * t582 = F.l6;
                                                            void * t583 = F.l12;
                                                            uint32_t t584 = GM_LD(uint32_t, (((uint8_t *)t583) + 8));
                                                            uint64_t t585 = GM_LD(uint64_t, (((uint8_t *)t582) + (uintptr_t)t584 * 8));
                                                            double t586;
                                                            memset(&t586, 0, sizeof t586); memcpy(&t586, ((uint8_t *)&t585), sizeof t586 < 8 ? sizeof t586 : 8);
                                                            void * t587 = F.l6;
                                                            void * t588 = F.l12;
                                                            uint32_t t589 = GM_LD(uint32_t, (((uint8_t *)t588) + 12));
                                                            uint64_t t590 = GM_LD(uint64_t, (((uint8_t *)t587) + (uintptr_t)t589 * 8));
                                                            double t591;
                                                            memset(&t591, 0, sizeof t591); memcpy(&t591, ((uint8_t *)&t590), sizeof t591 < 8 ? sizeof t591 : 8);
                                                            double t592 = (t586 + t591);
                                                            uint64_t t593;
                                                            memset(&t593, 0, sizeof t593); memcpy(&t593, ((uint8_t *)&t592), sizeof t593 < 8 ? sizeof t593 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t579) + (uintptr_t)t581 * 8), t593);
                                                            goto gm_lb9;
                                                        }
gm_lb30:;
                                                        {
                                                            uint8_t t594 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t595 = (uint8_t)(t594 == ((uint8_t)23ULL));
                                                            if (!t595) {
                                                                goto gm_lb31;
                                                            }
                                                            void * t596 = F.l6;
                                                            void * t597 = F.l12;
                                                            uint32_t t598 = GM_LD(uint32_t, (((uint8_t *)t597) + 4));
                                                            void * t599 = F.l6;
                                                            void * t600 = F.l12;
                                                            uint32_t t601 = GM_LD(uint32_t, (((uint8_t *)t600) + 8));
                                                            uint64_t t602 = GM_LD(uint64_t, (((uint8_t *)t599) + (uintptr_t)t601 * 8));
                                                            double t603;
                                                            memset(&t603, 0, sizeof t603); memcpy(&t603, ((uint8_t *)&t602), sizeof t603 < 8 ? sizeof t603 : 8);
                                                            void * t604 = F.l6;
                                                            void * t605 = F.l12;
                                                            uint32_t t606 = GM_LD(uint32_t, (((uint8_t *)t605) + 12));
                                                            uint64_t t607 = GM_LD(uint64_t, (((uint8_t *)t604) + (uintptr_t)t606 * 8));
                                                            double t608;
                                                            memset(&t608, 0, sizeof t608); memcpy(&t608, ((uint8_t *)&t607), sizeof t608 < 8 ? sizeof t608 : 8);
                                                            double t609 = (t603 - t608);
                                                            uint64_t t610;
                                                            memset(&t610, 0, sizeof t610); memcpy(&t610, ((uint8_t *)&t609), sizeof t610 < 8 ? sizeof t610 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t596) + (uintptr_t)t598 * 8), t610);
                                                            goto gm_lb9;
                                                        }
gm_lb31:;
                                                        {
                                                            uint8_t t611 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t612 = (uint8_t)(t611 == ((uint8_t)24ULL));
                                                            if (!t612) {
                                                                goto gm_lb32;
                                                            }
                                                            void * t613 = F.l6;
                                                            void * t614 = F.l12;
                                                            uint32_t t615 = GM_LD(uint32_t, (((uint8_t *)t614) + 4));
                                                            void * t616 = F.l6;
                                                            void * t617 = F.l12;
                                                            uint32_t t618 = GM_LD(uint32_t, (((uint8_t *)t617) + 8));
                                                            uint64_t t619 = GM_LD(uint64_t, (((uint8_t *)t616) + (uintptr_t)t618 * 8));
                                                            double t620;
                                                            memset(&t620, 0, sizeof t620); memcpy(&t620, ((uint8_t *)&t619), sizeof t620 < 8 ? sizeof t620 : 8);
                                                            void * t621 = F.l6;
                                                            void * t622 = F.l12;
                                                            uint32_t t623 = GM_LD(uint32_t, (((uint8_t *)t622) + 12));
                                                            uint64_t t624 = GM_LD(uint64_t, (((uint8_t *)t621) + (uintptr_t)t623 * 8));
                                                            double t625;
                                                            memset(&t625, 0, sizeof t625); memcpy(&t625, ((uint8_t *)&t624), sizeof t625 < 8 ? sizeof t625 : 8);
                                                            double t626 = (t620 * t625);
                                                            uint64_t t627;
                                                            memset(&t627, 0, sizeof t627); memcpy(&t627, ((uint8_t *)&t626), sizeof t627 < 8 ? sizeof t627 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t613) + (uintptr_t)t615 * 8), t627);
                                                            goto gm_lb9;
                                                        }
gm_lb32:;
                                                        {
                                                            uint8_t t628 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t629 = (uint8_t)(t628 == ((uint8_t)25ULL));
                                                            if (!t629) {
                                                                goto gm_lb33;
                                                            }
                                                            void * t630 = F.l6;
                                                            void * t631 = F.l12;
                                                            uint32_t t632 = GM_LD(uint32_t, (((uint8_t *)t631) + 4));
                                                            void * t633 = F.l6;
                                                            void * t634 = F.l12;
                                                            uint32_t t635 = GM_LD(uint32_t, (((uint8_t *)t634) + 8));
                                                            uint64_t t636 = GM_LD(uint64_t, (((uint8_t *)t633) + (uintptr_t)t635 * 8));
                                                            double t637;
                                                            memset(&t637, 0, sizeof t637); memcpy(&t637, ((uint8_t *)&t636), sizeof t637 < 8 ? sizeof t637 : 8);
                                                            void * t638 = F.l6;
                                                            void * t639 = F.l12;
                                                            uint32_t t640 = GM_LD(uint32_t, (((uint8_t *)t639) + 12));
                                                            uint64_t t641 = GM_LD(uint64_t, (((uint8_t *)t638) + (uintptr_t)t640 * 8));
                                                            double t642;
                                                            memset(&t642, 0, sizeof t642); memcpy(&t642, ((uint8_t *)&t641), sizeof t642 < 8 ? sizeof t642 : 8);
                                                            double t643 = (t637 / t642);
                                                            uint64_t t644;
                                                            memset(&t644, 0, sizeof t644); memcpy(&t644, ((uint8_t *)&t643), sizeof t644 < 8 ? sizeof t644 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t630) + (uintptr_t)t632 * 8), t644);
                                                            goto gm_lb9;
                                                        }
gm_lb33:;
                                                        {
                                                            uint8_t t645 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t646 = (uint8_t)(t645 == ((uint8_t)26ULL));
                                                            if (!t646) {
                                                                goto gm_lb34;
                                                            }
                                                            void * t647 = F.l6;
                                                            void * t648 = F.l12;
                                                            uint32_t t649 = GM_LD(uint32_t, (((uint8_t *)t648) + 4));
                                                            void * t650 = F.l6;
                                                            void * t651 = F.l12;
                                                            uint32_t t652 = GM_LD(uint32_t, (((uint8_t *)t651) + 8));
                                                            uint64_t t653 = GM_LD(uint64_t, (((uint8_t *)t650) + (uintptr_t)t652 * 8));
                                                            void * t654 = F.l6;
                                                            void * t655 = F.l12;
                                                            uint32_t t656 = GM_LD(uint32_t, (((uint8_t *)t655) + 12));
                                                            uint64_t t657 = GM_LD(uint64_t, (((uint8_t *)t654) + (uintptr_t)t656 * 8));
                                                            uint64_t t658 = (uint64_t)(t653 & t657);
                                                            GM_ST(uint64_t, (((uint8_t *)t647) + (uintptr_t)t649 * 8), t658);
                                                            goto gm_lb9;
                                                        }
gm_lb34:;
                                                        {
                                                            uint8_t t659 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t660 = (uint8_t)(t659 == ((uint8_t)27ULL));
                                                            if (!t660) {
                                                                goto gm_lb35;
                                                            }
                                                            void * t661 = F.l6;
                                                            void * t662 = F.l12;
                                                            uint32_t t663 = GM_LD(uint32_t, (((uint8_t *)t662) + 4));
                                                            void * t664 = F.l6;
                                                            void * t665 = F.l12;
                                                            uint32_t t666 = GM_LD(uint32_t, (((uint8_t *)t665) + 8));
                                                            uint64_t t667 = GM_LD(uint64_t, (((uint8_t *)t664) + (uintptr_t)t666 * 8));
                                                            void * t668 = F.l6;
                                                            void * t669 = F.l12;
                                                            uint32_t t670 = GM_LD(uint32_t, (((uint8_t *)t669) + 12));
                                                            uint64_t t671 = GM_LD(uint64_t, (((uint8_t *)t668) + (uintptr_t)t670 * 8));
                                                            uint64_t t672 = (uint64_t)(t667 | t671);
                                                            GM_ST(uint64_t, (((uint8_t *)t661) + (uintptr_t)t663 * 8), t672);
                                                            goto gm_lb9;
                                                        }
gm_lb35:;
                                                        {
                                                            uint8_t t673 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t674 = (uint8_t)(t673 == ((uint8_t)28ULL));
                                                            if (!t674) {
                                                                goto gm_lb36;
                                                            }
                                                            void * t675 = F.l6;
                                                            void * t676 = F.l12;
                                                            uint32_t t677 = GM_LD(uint32_t, (((uint8_t *)t676) + 4));
                                                            void * t678 = F.l6;
                                                            void * t679 = F.l12;
                                                            uint32_t t680 = GM_LD(uint32_t, (((uint8_t *)t679) + 8));
                                                            uint64_t t681 = GM_LD(uint64_t, (((uint8_t *)t678) + (uintptr_t)t680 * 8));
                                                            void * t682 = F.l6;
                                                            void * t683 = F.l12;
                                                            uint32_t t684 = GM_LD(uint32_t, (((uint8_t *)t683) + 12));
                                                            uint64_t t685 = GM_LD(uint64_t, (((uint8_t *)t682) + (uintptr_t)t684 * 8));
                                                            uint64_t t686 = (uint64_t)(t681 ^ t685);
                                                            GM_ST(uint64_t, (((uint8_t *)t675) + (uintptr_t)t677 * 8), t686);
                                                            goto gm_lb9;
                                                        }
gm_lb36:;
                                                        {
                                                            uint8_t t687 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t688 = (uint8_t)(t687 == ((uint8_t)29ULL));
                                                            if (!t688) {
                                                                goto gm_lb37;
                                                            }
                                                            void * t689 = F.l6;
                                                            void * t690 = F.l12;
                                                            uint32_t t691 = GM_LD(uint32_t, (((uint8_t *)t690) + 4));
                                                            void * t692 = (void *)(((uint8_t *)t689) + (uintptr_t)t691 * 8);
                                                            F.l16 = t692;
                                                            void * t693 = F.l16;
                                                            void * t694 = F.l16;
                                                            uint64_t t695 = GM_LD(uint64_t, ((uint8_t *)t694));
                                                            void * t696 = F.l12;
                                                            uint32_t t697 = GM_LD(uint32_t, (((uint8_t *)t696) + 8));
                                                            uint64_t t698 = (uint64_t)t697;
                                                            void * t699 = F.l12;
                                                            uint32_t t700 = GM_LD(uint32_t, (((uint8_t *)t699) + 12));
                                                            uint64_t t701 = (uint64_t)t700;
                                                            unsigned __int128 n702 = (unsigned __int128)((uint64_t)32ULL);
                                                            if (n702 >= 64) gm_trap_shift((uint64_t)n702, "u64", gm_srcgc0h5so8ul3j, 329, 54);
                                                            uint64_t r703 = (uint64_t)((uint64_t)t701 << (int)n702);
                                                            bool o704 = (uint64_t)(r703 >> (int)n702) != t701;
                                                            uint64_t t705 = r703;
                                                            uint64_t t706 = (uint64_t)(t698 | t705);
                                                            uint64_t r707; bool o708 = __builtin_add_overflow(t695, t706, &r707);
                                                            uint64_t t709 = r707;
                                                            GM_ST(uint64_t, ((uint8_t *)t693), t709);
                                                            goto gm_lb9;
                                                        }
gm_lb37:;
                                                    }
                                                    {
                                                        {
                                                            uint8_t t710 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t711 = (uint8_t)(t710 == ((uint8_t)30ULL));
                                                            if (!t711) {
                                                                goto gm_lb38;
                                                            }
                                                            void * t712 = F.l6;
                                                            void * t713 = F.l12;
                                                            uint32_t t714 = GM_LD(uint32_t, (((uint8_t *)t713) + 4));
                                                            void * t715 = F.l6;
                                                            void * t716 = F.l12;
                                                            uint32_t t717 = GM_LD(uint32_t, (((uint8_t *)t716) + 8));
                                                            uint64_t t718 = GM_LD(uint64_t, (((uint8_t *)t715) + (uintptr_t)t717 * 8));
                                                            uint8_t t719 = ((t718 == ((uint64_t)0ULL)));
                                                            if (t719) {
                                                                F.l83 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l83 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t720 = F.l83;
                                                            GM_ST(uint64_t, (((uint8_t *)t712) + (uintptr_t)t714 * 8), t720);
                                                            goto gm_lb9;
                                                        }
gm_lb38:;
                                                        {
                                                            uint8_t t721 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t722 = (uint8_t)(t721 == ((uint8_t)31ULL));
                                                            if (!t722) {
                                                                goto gm_lb39;
                                                            }
                                                            void * t723 = F.l6;
                                                            void * t724 = F.l12;
                                                            uint32_t t725 = GM_LD(uint32_t, (((uint8_t *)t724) + 4));
                                                            void * t726 = F.l6;
                                                            void * t727 = F.l12;
                                                            uint32_t t728 = GM_LD(uint32_t, (((uint8_t *)t727) + 8));
                                                            uint64_t t729 = GM_LD(uint64_t, (((uint8_t *)t726) + (uintptr_t)t728 * 8));
                                                            void * t730 = F.l12;
                                                            uint16_t t731 = GM_LD(uint16_t, (((uint8_t *)t730) + 2));
                                                            uint32_t t732 = (uint32_t)t731;
                                                            uint64_t t733 = gm_f_mask64_vvoc1f6(t732);
                                                            uint64_t t734 = (uint64_t)(t729 & t733);
                                                            GM_ST(uint64_t, (((uint8_t *)t723) + (uintptr_t)t725 * 8), t734);
                                                            goto gm_lb9;
                                                        }
gm_lb39:;
                                                        {
                                                            uint8_t t735 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t736 = (uint8_t)(t735 == ((uint8_t)32ULL));
                                                            if (!t736) {
                                                                goto gm_lb40;
                                                            }
                                                            void * t737 = F.l6;
                                                            void * t738 = F.l12;
                                                            uint32_t t739 = GM_LD(uint32_t, (((uint8_t *)t738) + 4));
                                                            void * t740 = F.l6;
                                                            void * t741 = F.l12;
                                                            uint32_t t742 = GM_LD(uint32_t, (((uint8_t *)t741) + 8));
                                                            uint64_t t743 = GM_LD(uint64_t, (((uint8_t *)t740) + (uintptr_t)t742 * 8));
                                                            void * t744 = F.l12;
                                                            uint8_t t745 = GM_LD(uint8_t, (((uint8_t *)t744) + 1));
                                                            uint32_t t746 = (uint32_t)t745;
                                                            int64_t t747 = gm_f_sext_g6f00aa(t743, t746);
                                                            uint64_t t748;
                                                            memset(&t748, 0, sizeof t748); memcpy(&t748, ((uint8_t *)&t747), sizeof t748 < 8 ? sizeof t748 : 8);
                                                            void * t749 = F.l12;
                                                            uint16_t t750 = GM_LD(uint16_t, (((uint8_t *)t749) + 2));
                                                            uint32_t t751 = (uint32_t)t750;
                                                            uint64_t t752 = gm_f_mask64_vvoc1f6(t751);
                                                            uint64_t t753 = (uint64_t)(t748 & t752);
                                                            GM_ST(uint64_t, (((uint8_t *)t737) + (uintptr_t)t739 * 8), t753);
                                                            goto gm_lb9;
                                                        }
gm_lb40:;
                                                        {
                                                            uint8_t t754 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t755 = (uint8_t)(t754 == ((uint8_t)33ULL));
                                                            if (!t755) {
                                                                goto gm_lb41;
                                                            }
                                                            void * t756 = F.l6;
                                                            void * t757 = F.l12;
                                                            uint32_t t758 = GM_LD(uint32_t, (((uint8_t *)t757) + 4));
                                                            void * t759 = F.l6;
                                                            void * t760 = F.l12;
                                                            uint32_t t761 = GM_LD(uint32_t, (((uint8_t *)t760) + 8));
                                                            uint64_t t762 = GM_LD(uint64_t, (((uint8_t *)t759) + (uintptr_t)t761 * 8));
                                                            void * t763 = F.l6;
                                                            void * t764 = F.l12;
                                                            uint32_t t765 = GM_LD(uint32_t, (((uint8_t *)t764) + 12));
                                                            uint64_t t766 = GM_LD(uint64_t, (((uint8_t *)t763) + (uintptr_t)t765 * 8));
                                                            uint8_t t767 = (t762 < t766);
                                                            if (t767) {
                                                                F.l84 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l84 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t768 = F.l84;
                                                            GM_ST(uint64_t, (((uint8_t *)t756) + (uintptr_t)t758 * 8), t768);
                                                            goto gm_lb9;
                                                        }
gm_lb41:;
                                                        {
                                                            uint8_t t769 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t770 = (uint8_t)(t769 == ((uint8_t)34ULL));
                                                            if (!t770) {
                                                                goto gm_lb42;
                                                            }
                                                            void * t771 = F.l6;
                                                            void * t772 = F.l12;
                                                            uint32_t t773 = GM_LD(uint32_t, (((uint8_t *)t772) + 4));
                                                            void * t774 = F.l6;
                                                            void * t775 = F.l12;
                                                            uint32_t t776 = GM_LD(uint32_t, (((uint8_t *)t775) + 8));
                                                            uint64_t t777 = GM_LD(uint64_t, (((uint8_t *)t774) + (uintptr_t)t776 * 8));
                                                            void * t778 = F.l6;
                                                            void * t779 = F.l12;
                                                            uint32_t t780 = GM_LD(uint32_t, (((uint8_t *)t779) + 12));
                                                            uint64_t t781 = GM_LD(uint64_t, (((uint8_t *)t778) + (uintptr_t)t780 * 8));
                                                            uint8_t t782 = (t777 <= t781);
                                                            if (t782) {
                                                                F.l85 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l85 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t783 = F.l85;
                                                            GM_ST(uint64_t, (((uint8_t *)t771) + (uintptr_t)t773 * 8), t783);
                                                            goto gm_lb9;
                                                        }
gm_lb42:;
                                                        {
                                                            uint8_t t784 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t785 = (uint8_t)(t784 == ((uint8_t)35ULL));
                                                            if (!t785) {
                                                                goto gm_lb43;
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
                                                            uint8_t t799 = (t793 < t798);
                                                            if (t799) {
                                                                F.l86 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l86 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t800 = F.l86;
                                                            GM_ST(uint64_t, (((uint8_t *)t786) + (uintptr_t)t788 * 8), t800);
                                                            goto gm_lb9;
                                                        }
gm_lb43:;
                                                        {
                                                            uint8_t t801 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t802 = (uint8_t)(t801 == ((uint8_t)36ULL));
                                                            if (!t802) {
                                                                goto gm_lb44;
                                                            }
                                                            void * t803 = F.l6;
                                                            void * t804 = F.l12;
                                                            uint32_t t805 = GM_LD(uint32_t, (((uint8_t *)t804) + 4));
                                                            void * t806 = F.l6;
                                                            void * t807 = F.l12;
                                                            uint32_t t808 = GM_LD(uint32_t, (((uint8_t *)t807) + 8));
                                                            uint64_t t809 = GM_LD(uint64_t, (((uint8_t *)t806) + (uintptr_t)t808 * 8));
                                                            int64_t t810;
                                                            memset(&t810, 0, sizeof t810); memcpy(&t810, ((uint8_t *)&t809), sizeof t810 < 8 ? sizeof t810 : 8);
                                                            void * t811 = F.l6;
                                                            void * t812 = F.l12;
                                                            uint32_t t813 = GM_LD(uint32_t, (((uint8_t *)t812) + 12));
                                                            uint64_t t814 = GM_LD(uint64_t, (((uint8_t *)t811) + (uintptr_t)t813 * 8));
                                                            int64_t t815;
                                                            memset(&t815, 0, sizeof t815); memcpy(&t815, ((uint8_t *)&t814), sizeof t815 < 8 ? sizeof t815 : 8);
                                                            uint8_t t816 = (t810 <= t815);
                                                            if (t816) {
                                                                F.l87 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l87 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t817 = F.l87;
                                                            GM_ST(uint64_t, (((uint8_t *)t803) + (uintptr_t)t805 * 8), t817);
                                                            goto gm_lb9;
                                                        }
gm_lb44:;
                                                        {
                                                            uint8_t t818 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t819 = (uint8_t)(t818 == ((uint8_t)37ULL));
                                                            if (!t819) {
                                                                goto gm_lb45;
                                                            }
                                                            void * t820 = F.l6;
                                                            void * t821 = F.l12;
                                                            uint32_t t822 = GM_LD(uint32_t, (((uint8_t *)t821) + 4));
                                                            void * t823 = F.l6;
                                                            void * t824 = F.l12;
                                                            uint32_t t825 = GM_LD(uint32_t, (((uint8_t *)t824) + 8));
                                                            uint64_t t826 = GM_LD(uint64_t, (((uint8_t *)t823) + (uintptr_t)t825 * 8));
                                                            void * t827 = F.l12;
                                                            uint16_t t828 = GM_LD(uint16_t, (((uint8_t *)t827) + 2));
                                                            uint32_t t829 = (uint32_t)t828;
                                                            int64_t t830 = gm_f_sext_g6f00aa(t826, t829);
                                                            void * t831 = F.l6;
                                                            void * t832 = F.l12;
                                                            uint32_t t833 = GM_LD(uint32_t, (((uint8_t *)t832) + 12));
                                                            uint64_t t834 = GM_LD(uint64_t, (((uint8_t *)t831) + (uintptr_t)t833 * 8));
                                                            void * t835 = F.l12;
                                                            uint16_t t836 = GM_LD(uint16_t, (((uint8_t *)t835) + 2));
                                                            uint32_t t837 = (uint32_t)t836;
                                                            int64_t t838 = gm_f_sext_g6f00aa(t834, t837);
                                                            uint8_t t839 = (t830 < t838);
                                                            if (t839) {
                                                                F.l88 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l88 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t840 = F.l88;
                                                            GM_ST(uint64_t, (((uint8_t *)t820) + (uintptr_t)t822 * 8), t840);
                                                            goto gm_lb9;
                                                        }
gm_lb45:;
                                                        {
                                                            uint8_t t841 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t842 = (uint8_t)(t841 == ((uint8_t)38ULL));
                                                            if (!t842) {
                                                                goto gm_lb46;
                                                            }
                                                            void * t843 = F.l6;
                                                            void * t844 = F.l12;
                                                            uint32_t t845 = GM_LD(uint32_t, (((uint8_t *)t844) + 4));
                                                            void * t846 = F.l6;
                                                            void * t847 = F.l12;
                                                            uint32_t t848 = GM_LD(uint32_t, (((uint8_t *)t847) + 8));
                                                            uint64_t t849 = GM_LD(uint64_t, (((uint8_t *)t846) + (uintptr_t)t848 * 8));
                                                            void * t850 = F.l12;
                                                            uint16_t t851 = GM_LD(uint16_t, (((uint8_t *)t850) + 2));
                                                            uint32_t t852 = (uint32_t)t851;
                                                            int64_t t853 = gm_f_sext_g6f00aa(t849, t852);
                                                            void * t854 = F.l6;
                                                            void * t855 = F.l12;
                                                            uint32_t t856 = GM_LD(uint32_t, (((uint8_t *)t855) + 12));
                                                            uint64_t t857 = GM_LD(uint64_t, (((uint8_t *)t854) + (uintptr_t)t856 * 8));
                                                            void * t858 = F.l12;
                                                            uint16_t t859 = GM_LD(uint16_t, (((uint8_t *)t858) + 2));
                                                            uint32_t t860 = (uint32_t)t859;
                                                            int64_t t861 = gm_f_sext_g6f00aa(t857, t860);
                                                            uint8_t t862 = (t853 <= t861);
                                                            if (t862) {
                                                                F.l89 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l89 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t863 = F.l89;
                                                            GM_ST(uint64_t, (((uint8_t *)t843) + (uintptr_t)t845 * 8), t863);
                                                            goto gm_lb9;
                                                        }
gm_lb46:;
                                                        {
                                                            uint8_t t864 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t865 = (uint8_t)(t864 == ((uint8_t)39ULL));
                                                            if (!t865) {
                                                                goto gm_lb47;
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
                                                            uint8_t t879 = (t873 < t878);
                                                            if (t879) {
                                                                F.l90 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l90 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t880 = F.l90;
                                                            GM_ST(uint64_t, (((uint8_t *)t866) + (uintptr_t)t868 * 8), t880);
                                                            goto gm_lb9;
                                                        }
gm_lb47:;
                                                        {
                                                            uint8_t t881 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t882 = (uint8_t)(t881 == ((uint8_t)40ULL));
                                                            if (!t882) {
                                                                goto gm_lb48;
                                                            }
                                                            void * t883 = F.l6;
                                                            void * t884 = F.l12;
                                                            uint32_t t885 = GM_LD(uint32_t, (((uint8_t *)t884) + 4));
                                                            void * t886 = F.l6;
                                                            void * t887 = F.l12;
                                                            uint32_t t888 = GM_LD(uint32_t, (((uint8_t *)t887) + 8));
                                                            uint64_t t889 = GM_LD(uint64_t, (((uint8_t *)t886) + (uintptr_t)t888 * 8));
                                                            double t890;
                                                            memset(&t890, 0, sizeof t890); memcpy(&t890, ((uint8_t *)&t889), sizeof t890 < 8 ? sizeof t890 : 8);
                                                            void * t891 = F.l6;
                                                            void * t892 = F.l12;
                                                            uint32_t t893 = GM_LD(uint32_t, (((uint8_t *)t892) + 12));
                                                            uint64_t t894 = GM_LD(uint64_t, (((uint8_t *)t891) + (uintptr_t)t893 * 8));
                                                            double t895;
                                                            memset(&t895, 0, sizeof t895); memcpy(&t895, ((uint8_t *)&t894), sizeof t895 < 8 ? sizeof t895 : 8);
                                                            uint8_t t896 = (t890 <= t895);
                                                            if (t896) {
                                                                F.l91 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l91 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t897 = F.l91;
                                                            GM_ST(uint64_t, (((uint8_t *)t883) + (uintptr_t)t885 * 8), t897);
                                                            goto gm_lb9;
                                                        }
gm_lb48:;
                                                        {
                                                            uint8_t t898 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t899 = (uint8_t)(t898 == ((uint8_t)41ULL));
                                                            if (!t899) {
                                                                goto gm_lb49;
                                                            }
                                                            void * t900 = F.l6;
                                                            void * t901 = F.l12;
                                                            uint32_t t902 = GM_LD(uint32_t, (((uint8_t *)t901) + 4));
                                                            void * t903 = F.l6;
                                                            void * t904 = F.l12;
                                                            uint32_t t905 = GM_LD(uint32_t, (((uint8_t *)t904) + 8));
                                                            uint64_t t906 = GM_LD(uint64_t, (((uint8_t *)t903) + (uintptr_t)t905 * 8));
                                                            void * t907 = F.l6;
                                                            void * t908 = F.l12;
                                                            uint32_t t909 = GM_LD(uint32_t, (((uint8_t *)t908) + 12));
                                                            uint64_t t910 = GM_LD(uint64_t, (((uint8_t *)t907) + (uintptr_t)t909 * 8));
                                                            uint8_t t911 = ((t906 == t910));
                                                            if (t911) {
                                                                F.l92 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l92 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t912 = F.l92;
                                                            GM_ST(uint64_t, (((uint8_t *)t900) + (uintptr_t)t902 * 8), t912);
                                                            goto gm_lb9;
                                                        }
gm_lb49:;
                                                        {
                                                            uint8_t t913 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t914 = (uint8_t)(t913 == ((uint8_t)42ULL));
                                                            if (!t914) {
                                                                goto gm_lb50;
                                                            }
                                                            void * t915 = F.l6;
                                                            void * t916 = F.l12;
                                                            uint32_t t917 = GM_LD(uint32_t, (((uint8_t *)t916) + 4));
                                                            void * t918 = F.l6;
                                                            void * t919 = F.l12;
                                                            uint32_t t920 = GM_LD(uint32_t, (((uint8_t *)t919) + 8));
                                                            uint64_t t921 = GM_LD(uint64_t, (((uint8_t *)t918) + (uintptr_t)t920 * 8));
                                                            void * t922 = F.l6;
                                                            void * t923 = F.l12;
                                                            uint32_t t924 = GM_LD(uint32_t, (((uint8_t *)t923) + 12));
                                                            uint64_t t925 = GM_LD(uint64_t, (((uint8_t *)t922) + (uintptr_t)t924 * 8));
                                                            uint8_t t926 = ((t921 == t925));
                                                            if (t926) {
                                                                F.l93 = ((uint64_t)0ULL);
                                                            } else {
                                                                F.l93 = ((uint64_t)1ULL);
                                                            }
                                                            uint64_t t927 = F.l93;
                                                            GM_ST(uint64_t, (((uint8_t *)t915) + (uintptr_t)t917 * 8), t927);
                                                            goto gm_lb9;
                                                        }
gm_lb50:;
                                                        {
                                                            uint8_t t928 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t929 = (uint8_t)(t928 == ((uint8_t)43ULL));
                                                            if (!t929) {
                                                                goto gm_lb51;
                                                            }
                                                            void * t930 = F.l6;
                                                            void * t931 = F.l12;
                                                            uint32_t t932 = GM_LD(uint32_t, (((uint8_t *)t931) + 4));
                                                            uint64_t t933 = GM_LD(uint64_t, (((uint8_t *)t930) + (uintptr_t)t932 * 8));
                                                            void * t934 = F.l6;
                                                            void * t935 = F.l12;
                                                            uint32_t t936 = GM_LD(uint32_t, (((uint8_t *)t935) + 8));
                                                            uint64_t t937 = GM_LD(uint64_t, (((uint8_t *)t934) + (uintptr_t)t936 * 8));
                                                            uint8_t t938 = (t933 < t937);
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
gm_lb51:;
                                                        {
                                                            uint8_t t945 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t946 = (uint8_t)(t945 == ((uint8_t)44ULL));
                                                            if (!t946) {
                                                                goto gm_lb52;
                                                            }
                                                            void * t947 = F.l6;
                                                            void * t948 = F.l12;
                                                            uint32_t t949 = GM_LD(uint32_t, (((uint8_t *)t948) + 4));
                                                            uint64_t t950 = GM_LD(uint64_t, (((uint8_t *)t947) + (uintptr_t)t949 * 8));
                                                            void * t951 = F.l6;
                                                            void * t952 = F.l12;
                                                            uint32_t t953 = GM_LD(uint32_t, (((uint8_t *)t952) + 8));
                                                            uint64_t t954 = GM_LD(uint64_t, (((uint8_t *)t951) + (uintptr_t)t953 * 8));
                                                            uint8_t t955 = (t950 <= t954);
                                                            uint8_t t956 = (uint8_t)!t955;
                                                            if (t956) {
                                                                void * t957 = F.l7;
                                                                void * t958 = F.l12;
                                                                uint32_t t959 = GM_LD(uint32_t, (((uint8_t *)t958) + 12));
                                                                uint64_t t960 = (uint64_t)t959;
                                                                void * t961 = gm_f_bc_at_91tc4br(t957, t960);
                                                                F.l9 = t961;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb52:;
                                                        {
                                                            uint8_t t962 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t963 = (uint8_t)(t962 == ((uint8_t)45ULL));
                                                            if (!t963) {
                                                                goto gm_lb53;
                                                            }
                                                            void * t964 = F.l6;
                                                            void * t965 = F.l12;
                                                            uint32_t t966 = GM_LD(uint32_t, (((uint8_t *)t965) + 4));
                                                            uint64_t t967 = GM_LD(uint64_t, (((uint8_t *)t964) + (uintptr_t)t966 * 8));
                                                            int64_t t968;
                                                            memset(&t968, 0, sizeof t968); memcpy(&t968, ((uint8_t *)&t967), sizeof t968 < 8 ? sizeof t968 : 8);
                                                            void * t969 = F.l6;
                                                            void * t970 = F.l12;
                                                            uint32_t t971 = GM_LD(uint32_t, (((uint8_t *)t970) + 8));
                                                            uint64_t t972 = GM_LD(uint64_t, (((uint8_t *)t969) + (uintptr_t)t971 * 8));
                                                            int64_t t973;
                                                            memset(&t973, 0, sizeof t973); memcpy(&t973, ((uint8_t *)&t972), sizeof t973 < 8 ? sizeof t973 : 8);
                                                            uint8_t t974 = (t968 < t973);
                                                            uint8_t t975 = (uint8_t)!t974;
                                                            if (t975) {
                                                                void * t976 = F.l7;
                                                                void * t977 = F.l12;
                                                                uint32_t t978 = GM_LD(uint32_t, (((uint8_t *)t977) + 12));
                                                                uint64_t t979 = (uint64_t)t978;
                                                                void * t980 = gm_f_bc_at_91tc4br(t976, t979);
                                                                F.l9 = t980;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb53:;
                                                        {
                                                            uint8_t t981 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t982 = (uint8_t)(t981 == ((uint8_t)46ULL));
                                                            if (!t982) {
                                                                goto gm_lb54;
                                                            }
                                                            void * t983 = F.l6;
                                                            void * t984 = F.l12;
                                                            uint32_t t985 = GM_LD(uint32_t, (((uint8_t *)t984) + 4));
                                                            uint64_t t986 = GM_LD(uint64_t, (((uint8_t *)t983) + (uintptr_t)t985 * 8));
                                                            int64_t t987;
                                                            memset(&t987, 0, sizeof t987); memcpy(&t987, ((uint8_t *)&t986), sizeof t987 < 8 ? sizeof t987 : 8);
                                                            void * t988 = F.l6;
                                                            void * t989 = F.l12;
                                                            uint32_t t990 = GM_LD(uint32_t, (((uint8_t *)t989) + 8));
                                                            uint64_t t991 = GM_LD(uint64_t, (((uint8_t *)t988) + (uintptr_t)t990 * 8));
                                                            int64_t t992;
                                                            memset(&t992, 0, sizeof t992); memcpy(&t992, ((uint8_t *)&t991), sizeof t992 < 8 ? sizeof t992 : 8);
                                                            uint8_t t993 = (t987 <= t992);
                                                            uint8_t t994 = (uint8_t)!t993;
                                                            if (t994) {
                                                                void * t995 = F.l7;
                                                                void * t996 = F.l12;
                                                                uint32_t t997 = GM_LD(uint32_t, (((uint8_t *)t996) + 12));
                                                                uint64_t t998 = (uint64_t)t997;
                                                                void * t999 = gm_f_bc_at_91tc4br(t995, t998);
                                                                F.l9 = t999;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb54:;
                                                        {
                                                            uint8_t t1000 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1001 = (uint8_t)(t1000 == ((uint8_t)47ULL));
                                                            if (!t1001) {
                                                                goto gm_lb55;
                                                            }
                                                            void * t1002 = F.l6;
                                                            void * t1003 = F.l12;
                                                            uint32_t t1004 = GM_LD(uint32_t, (((uint8_t *)t1003) + 4));
                                                            uint64_t t1005 = GM_LD(uint64_t, (((uint8_t *)t1002) + (uintptr_t)t1004 * 8));
                                                            void * t1006 = F.l12;
                                                            uint16_t t1007 = GM_LD(uint16_t, (((uint8_t *)t1006) + 2));
                                                            uint32_t t1008 = (uint32_t)t1007;
                                                            int64_t t1009 = gm_f_sext_g6f00aa(t1005, t1008);
                                                            void * t1010 = F.l6;
                                                            void * t1011 = F.l12;
                                                            uint32_t t1012 = GM_LD(uint32_t, (((uint8_t *)t1011) + 8));
                                                            uint64_t t1013 = GM_LD(uint64_t, (((uint8_t *)t1010) + (uintptr_t)t1012 * 8));
                                                            void * t1014 = F.l12;
                                                            uint16_t t1015 = GM_LD(uint16_t, (((uint8_t *)t1014) + 2));
                                                            uint32_t t1016 = (uint32_t)t1015;
                                                            int64_t t1017 = gm_f_sext_g6f00aa(t1013, t1016);
                                                            uint8_t t1018 = (t1009 < t1017);
                                                            uint8_t t1019 = (uint8_t)!t1018;
                                                            if (t1019) {
                                                                void * t1020 = F.l7;
                                                                void * t1021 = F.l12;
                                                                uint32_t t1022 = GM_LD(uint32_t, (((uint8_t *)t1021) + 12));
                                                                uint64_t t1023 = (uint64_t)t1022;
                                                                void * t1024 = gm_f_bc_at_91tc4br(t1020, t1023);
                                                                F.l9 = t1024;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb55:;
                                                        {
                                                            uint8_t t1025 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1026 = (uint8_t)(t1025 == ((uint8_t)48ULL));
                                                            if (!t1026) {
                                                                goto gm_lb56;
                                                            }
                                                            void * t1027 = F.l6;
                                                            void * t1028 = F.l12;
                                                            uint32_t t1029 = GM_LD(uint32_t, (((uint8_t *)t1028) + 4));
                                                            uint64_t t1030 = GM_LD(uint64_t, (((uint8_t *)t1027) + (uintptr_t)t1029 * 8));
                                                            void * t1031 = F.l12;
                                                            uint16_t t1032 = GM_LD(uint16_t, (((uint8_t *)t1031) + 2));
                                                            uint32_t t1033 = (uint32_t)t1032;
                                                            int64_t t1034 = gm_f_sext_g6f00aa(t1030, t1033);
                                                            void * t1035 = F.l6;
                                                            void * t1036 = F.l12;
                                                            uint32_t t1037 = GM_LD(uint32_t, (((uint8_t *)t1036) + 8));
                                                            uint64_t t1038 = GM_LD(uint64_t, (((uint8_t *)t1035) + (uintptr_t)t1037 * 8));
                                                            void * t1039 = F.l12;
                                                            uint16_t t1040 = GM_LD(uint16_t, (((uint8_t *)t1039) + 2));
                                                            uint32_t t1041 = (uint32_t)t1040;
                                                            int64_t t1042 = gm_f_sext_g6f00aa(t1038, t1041);
                                                            uint8_t t1043 = (t1034 <= t1042);
                                                            uint8_t t1044 = (uint8_t)!t1043;
                                                            if (t1044) {
                                                                void * t1045 = F.l7;
                                                                void * t1046 = F.l12;
                                                                uint32_t t1047 = GM_LD(uint32_t, (((uint8_t *)t1046) + 12));
                                                                uint64_t t1048 = (uint64_t)t1047;
                                                                void * t1049 = gm_f_bc_at_91tc4br(t1045, t1048);
                                                                F.l9 = t1049;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb56:;
                                                        {
                                                            uint8_t t1050 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1051 = (uint8_t)(t1050 == ((uint8_t)49ULL));
                                                            if (!t1051) {
                                                                goto gm_lb57;
                                                            }
                                                            void * t1052 = F.l6;
                                                            void * t1053 = F.l12;
                                                            uint32_t t1054 = GM_LD(uint32_t, (((uint8_t *)t1053) + 4));
                                                            uint64_t t1055 = GM_LD(uint64_t, (((uint8_t *)t1052) + (uintptr_t)t1054 * 8));
                                                            double t1056;
                                                            memset(&t1056, 0, sizeof t1056); memcpy(&t1056, ((uint8_t *)&t1055), sizeof t1056 < 8 ? sizeof t1056 : 8);
                                                            void * t1057 = F.l6;
                                                            void * t1058 = F.l12;
                                                            uint32_t t1059 = GM_LD(uint32_t, (((uint8_t *)t1058) + 8));
                                                            uint64_t t1060 = GM_LD(uint64_t, (((uint8_t *)t1057) + (uintptr_t)t1059 * 8));
                                                            double t1061;
                                                            memset(&t1061, 0, sizeof t1061); memcpy(&t1061, ((uint8_t *)&t1060), sizeof t1061 < 8 ? sizeof t1061 : 8);
                                                            uint8_t t1062 = (t1056 < t1061);
                                                            uint8_t t1063 = (uint8_t)!t1062;
                                                            if (t1063) {
                                                                void * t1064 = F.l7;
                                                                void * t1065 = F.l12;
                                                                uint32_t t1066 = GM_LD(uint32_t, (((uint8_t *)t1065) + 12));
                                                                uint64_t t1067 = (uint64_t)t1066;
                                                                void * t1068 = gm_f_bc_at_91tc4br(t1064, t1067);
                                                                F.l9 = t1068;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb57:;
                                                        {
                                                            uint8_t t1069 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1070 = (uint8_t)(t1069 == ((uint8_t)50ULL));
                                                            if (!t1070) {
                                                                goto gm_lb58;
                                                            }
                                                            void * t1071 = F.l6;
                                                            void * t1072 = F.l12;
                                                            uint32_t t1073 = GM_LD(uint32_t, (((uint8_t *)t1072) + 4));
                                                            uint64_t t1074 = GM_LD(uint64_t, (((uint8_t *)t1071) + (uintptr_t)t1073 * 8));
                                                            double t1075;
                                                            memset(&t1075, 0, sizeof t1075); memcpy(&t1075, ((uint8_t *)&t1074), sizeof t1075 < 8 ? sizeof t1075 : 8);
                                                            void * t1076 = F.l6;
                                                            void * t1077 = F.l12;
                                                            uint32_t t1078 = GM_LD(uint32_t, (((uint8_t *)t1077) + 8));
                                                            uint64_t t1079 = GM_LD(uint64_t, (((uint8_t *)t1076) + (uintptr_t)t1078 * 8));
                                                            double t1080;
                                                            memset(&t1080, 0, sizeof t1080); memcpy(&t1080, ((uint8_t *)&t1079), sizeof t1080 < 8 ? sizeof t1080 : 8);
                                                            uint8_t t1081 = (t1075 <= t1080);
                                                            uint8_t t1082 = (uint8_t)!t1081;
                                                            if (t1082) {
                                                                void * t1083 = F.l7;
                                                                void * t1084 = F.l12;
                                                                uint32_t t1085 = GM_LD(uint32_t, (((uint8_t *)t1084) + 12));
                                                                uint64_t t1086 = (uint64_t)t1085;
                                                                void * t1087 = gm_f_bc_at_91tc4br(t1083, t1086);
                                                                F.l9 = t1087;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb58:;
                                                        {
                                                            uint8_t t1088 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1089 = (uint8_t)(t1088 == ((uint8_t)51ULL));
                                                            if (!t1089) {
                                                                goto gm_lb59;
                                                            }
                                                            void * t1090 = F.l6;
                                                            void * t1091 = F.l12;
                                                            uint32_t t1092 = GM_LD(uint32_t, (((uint8_t *)t1091) + 4));
                                                            uint64_t t1093 = GM_LD(uint64_t, (((uint8_t *)t1090) + (uintptr_t)t1092 * 8));
                                                            void * t1094 = F.l6;
                                                            void * t1095 = F.l12;
                                                            uint32_t t1096 = GM_LD(uint32_t, (((uint8_t *)t1095) + 8));
                                                            uint64_t t1097 = GM_LD(uint64_t, (((uint8_t *)t1094) + (uintptr_t)t1096 * 8));
                                                            uint8_t t1098 = ((t1093 == t1097));
                                                            if (t1098) {
                                                                void * t1099 = F.l7;
                                                                void * t1100 = F.l12;
                                                                uint32_t t1101 = GM_LD(uint32_t, (((uint8_t *)t1100) + 12));
                                                                uint64_t t1102 = (uint64_t)t1101;
                                                                void * t1103 = gm_f_bc_at_91tc4br(t1099, t1102);
                                                                F.l9 = t1103;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb59:;
                                                        {
                                                            uint8_t t1104 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1105 = (uint8_t)(t1104 == ((uint8_t)52ULL));
                                                            if (!t1105) {
                                                                goto gm_lb60;
                                                            }
                                                            void * t1106 = F.l6;
                                                            void * t1107 = F.l12;
                                                            uint32_t t1108 = GM_LD(uint32_t, (((uint8_t *)t1107) + 4));
                                                            uint64_t t1109 = GM_LD(uint64_t, (((uint8_t *)t1106) + (uintptr_t)t1108 * 8));
                                                            void * t1110 = F.l6;
                                                            void * t1111 = F.l12;
                                                            uint32_t t1112 = GM_LD(uint32_t, (((uint8_t *)t1111) + 8));
                                                            uint64_t t1113 = GM_LD(uint64_t, (((uint8_t *)t1110) + (uintptr_t)t1112 * 8));
                                                            uint8_t t1114 = (!(t1109 == t1113));
                                                            if (t1114) {
                                                                void * t1115 = F.l7;
                                                                void * t1116 = F.l12;
                                                                uint32_t t1117 = GM_LD(uint32_t, (((uint8_t *)t1116) + 12));
                                                                uint64_t t1118 = (uint64_t)t1117;
                                                                void * t1119 = gm_f_bc_at_91tc4br(t1115, t1118);
                                                                F.l9 = t1119;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb60:;
                                                        {
                                                            uint8_t t1120 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1121 = (uint8_t)(t1120 == ((uint8_t)53ULL));
                                                            if (!t1121) {
                                                                goto gm_lb61;
                                                            }
                                                            void * t1122 = F.l7;
                                                            void * t1123 = F.l12;
                                                            uint32_t t1124 = GM_LD(uint32_t, (((uint8_t *)t1123) + 4));
                                                            uint64_t t1125 = (uint64_t)t1124;
                                                            void * t1126 = gm_f_bc_at_91tc4br(t1122, t1125);
                                                            F.l9 = t1126;
                                                            goto gm_lb8;
                                                        }
gm_lb61:;
                                                        {
                                                            uint8_t t1127 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1128 = (uint8_t)(t1127 == ((uint8_t)54ULL));
                                                            if (!t1128) {
                                                                goto gm_lb62;
                                                            }
                                                            void * t1129 = F.l6;
                                                            void * t1130 = F.l12;
                                                            uint32_t t1131 = GM_LD(uint32_t, (((uint8_t *)t1130) + 4));
                                                            uint64_t t1132 = GM_LD(uint64_t, (((uint8_t *)t1129) + (uintptr_t)t1131 * 8));
                                                            uint8_t t1133 = ((t1132 == ((uint64_t)0ULL)));
                                                            if (t1133) {
                                                                void * t1134 = F.l7;
                                                                void * t1135 = F.l12;
                                                                uint32_t t1136 = GM_LD(uint32_t, (((uint8_t *)t1135) + 12));
                                                                uint64_t t1137 = (uint64_t)t1136;
                                                                void * t1138 = gm_f_bc_at_91tc4br(t1134, t1137);
                                                                F.l9 = t1138;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb62:;
                                                        {
                                                            uint8_t t1139 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1140 = (uint8_t)(t1139 == ((uint8_t)55ULL));
                                                            if (!t1140) {
                                                                goto gm_lb63;
                                                            }
                                                            void * t1141 = F.l6;
                                                            void * t1142 = F.l12;
                                                            uint32_t t1143 = GM_LD(uint32_t, (((uint8_t *)t1142) + 4));
                                                            uint64_t t1144 = GM_LD(uint64_t, (((uint8_t *)t1141) + (uintptr_t)t1143 * 8));
                                                            uint8_t t1145 = (!(t1144 == ((uint64_t)0ULL)));
                                                            if (t1145) {
                                                                void * t1146 = F.l7;
                                                                void * t1147 = F.l12;
                                                                uint32_t t1148 = GM_LD(uint32_t, (((uint8_t *)t1147) + 12));
                                                                uint64_t t1149 = (uint64_t)t1148;
                                                                void * t1150 = gm_f_bc_at_91tc4br(t1146, t1149);
                                                                F.l9 = t1150;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb63:;
                                                        {
                                                            uint8_t t1151 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1152 = (uint8_t)(t1151 == ((uint8_t)56ULL));
                                                            if (!t1152) {
                                                                goto gm_lb64;
                                                            }
                                                            void * t1153 = F.l0;
                                                            uint64_t t1154 = GM_LD(uint64_t, ((((uint8_t *)t1153) + 1600) + 8));
                                                            uint8_t t1155 = (t1154 > ((uint64_t)1ULL));
                                                            if (t1155) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1156 = F.l7;
                                                            void * t1157 = F.l12;
                                                            uint32_t t1158 = GM_LD(uint32_t, (((uint8_t *)t1157) + 4));
                                                            uint64_t t1159 = (uint64_t)t1158;
                                                            void * t1160 = gm_f_bc_at_91tc4br(t1156, t1159);
                                                            F.l9 = t1160;
                                                            goto gm_lb8;
                                                        }
gm_lb64:;
                                                        {
                                                            uint8_t t1161 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1162 = (uint8_t)(t1161 == ((uint8_t)57ULL));
                                                            if (!t1162) {
                                                                goto gm_lb65;
                                                            }
                                                            void * t1163 = F.l6;
                                                            void * t1164 = F.l12;
                                                            uint32_t t1165 = GM_LD(uint32_t, (((uint8_t *)t1164) + 4));
                                                            void * t1166 = F.l6;
                                                            void * t1167 = F.l12;
                                                            uint32_t t1168 = GM_LD(uint32_t, (((uint8_t *)t1167) + 8));
                                                            uint64_t t1169 = (uint64_t)t1168;
                                                            void * t1170 = gm_f_fat_pnqciib(t1166, t1169);
                                                            uint64_t t1171 = gm_f_ld1_adb1ani(t1170);
                                                            GM_ST(uint64_t, (((uint8_t *)t1163) + (uintptr_t)t1165 * 8), t1171);
                                                            goto gm_lb9;
                                                        }
gm_lb65:;
                                                    }
                                                    {
                                                        {
                                                            uint8_t t1172 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1173 = (uint8_t)(t1172 == ((uint8_t)58ULL));
                                                            if (!t1173) {
                                                                goto gm_lb66;
                                                            }
                                                            void * t1174 = F.l6;
                                                            void * t1175 = F.l12;
                                                            uint32_t t1176 = GM_LD(uint32_t, (((uint8_t *)t1175) + 4));
                                                            void * t1177 = F.l6;
                                                            void * t1178 = F.l12;
                                                            uint32_t t1179 = GM_LD(uint32_t, (((uint8_t *)t1178) + 8));
                                                            uint64_t t1180 = (uint64_t)t1179;
                                                            void * t1181 = gm_f_fat_pnqciib(t1177, t1180);
                                                            uint64_t t1182 = gm_f_ld2_gce8h7a(t1181);
                                                            GM_ST(uint64_t, (((uint8_t *)t1174) + (uintptr_t)t1176 * 8), t1182);
                                                            goto gm_lb9;
                                                        }
gm_lb66:;
                                                        {
                                                            uint8_t t1183 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1184 = (uint8_t)(t1183 == ((uint8_t)59ULL));
                                                            if (!t1184) {
                                                                goto gm_lb67;
                                                            }
                                                            void * t1185 = F.l6;
                                                            void * t1186 = F.l12;
                                                            uint32_t t1187 = GM_LD(uint32_t, (((uint8_t *)t1186) + 4));
                                                            void * t1188 = F.l6;
                                                            void * t1189 = F.l12;
                                                            uint32_t t1190 = GM_LD(uint32_t, (((uint8_t *)t1189) + 8));
                                                            uint64_t t1191 = (uint64_t)t1190;
                                                            void * t1192 = gm_f_fat_pnqciib(t1188, t1191);
                                                            uint64_t t1193 = gm_f_ld4_lj8nmpt(t1192);
                                                            GM_ST(uint64_t, (((uint8_t *)t1185) + (uintptr_t)t1187 * 8), t1193);
                                                            goto gm_lb9;
                                                        }
gm_lb67:;
                                                        {
                                                            uint8_t t1194 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1195 = (uint8_t)(t1194 == ((uint8_t)60ULL));
                                                            if (!t1195) {
                                                                goto gm_lb68;
                                                            }
                                                            void * t1196 = F.l6;
                                                            void * t1197 = F.l12;
                                                            uint32_t t1198 = GM_LD(uint32_t, (((uint8_t *)t1197) + 4));
                                                            void * t1199 = F.l6;
                                                            void * t1200 = F.l12;
                                                            uint32_t t1201 = GM_LD(uint32_t, (((uint8_t *)t1200) + 8));
                                                            uint64_t t1202 = (uint64_t)t1201;
                                                            void * t1203 = gm_f_fat_pnqciib(t1199, t1202);
                                                            uint64_t t1204 = gm_f_ld8_ecs41ho(t1203);
                                                            GM_ST(uint64_t, (((uint8_t *)t1196) + (uintptr_t)t1198 * 8), t1204);
                                                            goto gm_lb9;
                                                        }
gm_lb68:;
                                                        {
                                                            uint8_t t1205 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1206 = (uint8_t)(t1205 == ((uint8_t)61ULL));
                                                            if (!t1206) {
                                                                goto gm_lb69;
                                                            }
                                                            void * t1207 = F.l6;
                                                            void * t1208 = F.l12;
                                                            uint32_t t1209 = GM_LD(uint32_t, (((uint8_t *)t1208) + 4));
                                                            uint64_t t1210 = (uint64_t)t1209;
                                                            void * t1211 = gm_f_fat_pnqciib(t1207, t1210);
                                                            void * t1212 = F.l6;
                                                            void * t1213 = F.l12;
                                                            uint32_t t1214 = GM_LD(uint32_t, (((uint8_t *)t1213) + 8));
                                                            uint64_t t1215 = GM_LD(uint64_t, (((uint8_t *)t1212) + (uintptr_t)t1214 * 8));
                                                            gm_f_st1_aqrj474(t1211, t1215);
                                                            goto gm_lb9;
                                                        }
gm_lb69:;
                                                        {
                                                            uint8_t t1216 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1217 = (uint8_t)(t1216 == ((uint8_t)62ULL));
                                                            if (!t1217) {
                                                                goto gm_lb70;
                                                            }
                                                            void * t1218 = F.l6;
                                                            void * t1219 = F.l12;
                                                            uint32_t t1220 = GM_LD(uint32_t, (((uint8_t *)t1219) + 4));
                                                            uint64_t t1221 = (uint64_t)t1220;
                                                            void * t1222 = gm_f_fat_pnqciib(t1218, t1221);
                                                            void * t1223 = F.l6;
                                                            void * t1224 = F.l12;
                                                            uint32_t t1225 = GM_LD(uint32_t, (((uint8_t *)t1224) + 8));
                                                            uint64_t t1226 = GM_LD(uint64_t, (((uint8_t *)t1223) + (uintptr_t)t1225 * 8));
                                                            gm_f_st2_lkdmkcq(t1222, t1226);
                                                            goto gm_lb9;
                                                        }
gm_lb70:;
                                                        {
                                                            uint8_t t1227 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1228 = (uint8_t)(t1227 == ((uint8_t)63ULL));
                                                            if (!t1228) {
                                                                goto gm_lb71;
                                                            }
                                                            void * t1229 = F.l6;
                                                            void * t1230 = F.l12;
                                                            uint32_t t1231 = GM_LD(uint32_t, (((uint8_t *)t1230) + 4));
                                                            uint64_t t1232 = (uint64_t)t1231;
                                                            void * t1233 = gm_f_fat_pnqciib(t1229, t1232);
                                                            void * t1234 = F.l6;
                                                            void * t1235 = F.l12;
                                                            uint32_t t1236 = GM_LD(uint32_t, (((uint8_t *)t1235) + 8));
                                                            uint64_t t1237 = GM_LD(uint64_t, (((uint8_t *)t1234) + (uintptr_t)t1236 * 8));
                                                            gm_f_st4_38u38jn(t1233, t1237);
                                                            goto gm_lb9;
                                                        }
gm_lb71:;
                                                        {
                                                            uint8_t t1238 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1239 = (uint8_t)(t1238 == ((uint8_t)64ULL));
                                                            if (!t1239) {
                                                                goto gm_lb72;
                                                            }
                                                            void * t1240 = F.l6;
                                                            void * t1241 = F.l12;
                                                            uint32_t t1242 = GM_LD(uint32_t, (((uint8_t *)t1241) + 4));
                                                            uint64_t t1243 = (uint64_t)t1242;
                                                            void * t1244 = gm_f_fat_pnqciib(t1240, t1243);
                                                            void * t1245 = F.l6;
                                                            void * t1246 = F.l12;
                                                            uint32_t t1247 = GM_LD(uint32_t, (((uint8_t *)t1246) + 8));
                                                            uint64_t t1248 = GM_LD(uint64_t, (((uint8_t *)t1245) + (uintptr_t)t1247 * 8));
                                                            gm_f_st8_6aops52(t1244, t1248);
                                                            goto gm_lb9;
                                                        }
gm_lb72:;
                                                        {
                                                            uint8_t t1249 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1250 = (uint8_t)(t1249 == ((uint8_t)65ULL));
                                                            if (!t1250) {
                                                                goto gm_lb73;
                                                            }
                                                            void * t1251 = F.l6;
                                                            void * t1252 = F.l12;
                                                            uint32_t t1253 = GM_LD(uint32_t, (((uint8_t *)t1252) + 4));
                                                            void * t1254 = F.l6;
                                                            void * t1255 = F.l12;
                                                            uint32_t t1256 = GM_LD(uint32_t, (((uint8_t *)t1255) + 8));
                                                            uint64_t t1257 = (uint64_t)t1256;
                                                            void * t1258 = F.l6;
                                                            void * t1259 = F.l12;
                                                            uint32_t t1260 = GM_LD(uint32_t, (((uint8_t *)t1259) + 12));
                                                            uint64_t t1261 = GM_LD(uint64_t, (((uint8_t *)t1258) + (uintptr_t)t1260 * 8));
                                                            uint64_t t1262 = gm_f_us_cuv01fp(t1261);
                                                            uint64_t r1263; bool o1264 = __builtin_add_overflow(t1257, t1262, &r1263);
                                                            if (o1264) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 409, 53);
                                                            uint64_t t1265 = r1263;
                                                            void * t1266 = gm_f_fat_pnqciib(t1254, t1265);
                                                            void * t1267 = F.l12;
                                                            uint8_t t1268 = GM_LD(uint8_t, (((uint8_t *)t1267) + 1));
                                                            uint64_t t1269 = gm_f_ldn_94iknnm(t1266, t1268);
                                                            GM_ST(uint64_t, (((uint8_t *)t1251) + (uintptr_t)t1253 * 8), t1269);
                                                            goto gm_lb9;
                                                        }
gm_lb73:;
                                                        {
                                                            uint8_t t1270 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1271 = (uint8_t)(t1270 == ((uint8_t)66ULL));
                                                            if (!t1271) {
                                                                goto gm_lb74;
                                                            }
                                                            void * t1272 = F.l6;
                                                            void * t1273 = F.l12;
                                                            uint32_t t1274 = GM_LD(uint32_t, (((uint8_t *)t1273) + 4));
                                                            uint64_t t1275 = (uint64_t)t1274;
                                                            void * t1276 = F.l6;
                                                            void * t1277 = F.l12;
                                                            uint32_t t1278 = GM_LD(uint32_t, (((uint8_t *)t1277) + 8));
                                                            uint64_t t1279 = GM_LD(uint64_t, (((uint8_t *)t1276) + (uintptr_t)t1278 * 8));
                                                            uint64_t t1280 = gm_f_us_cuv01fp(t1279);
                                                            uint64_t r1281; bool o1282 = __builtin_add_overflow(t1275, t1280, &r1281);
                                                            if (o1282) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 410, 42);
                                                            uint64_t t1283 = r1281;
                                                            void * t1284 = gm_f_fat_pnqciib(t1272, t1283);
                                                            void * t1285 = F.l12;
                                                            uint8_t t1286 = GM_LD(uint8_t, (((uint8_t *)t1285) + 1));
                                                            void * t1287 = F.l6;
                                                            void * t1288 = F.l12;
                                                            uint32_t t1289 = GM_LD(uint32_t, (((uint8_t *)t1288) + 12));
                                                            uint64_t t1290 = GM_LD(uint64_t, (((uint8_t *)t1287) + (uintptr_t)t1289 * 8));
                                                            gm_f_stn_cbrtno6(t1284, t1286, t1290);
                                                            goto gm_lb9;
                                                        }
gm_lb74:;
                                                        {
                                                            uint8_t t1291 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1292 = (uint8_t)(t1291 == ((uint8_t)67ULL));
                                                            if (!t1292) {
                                                                goto gm_lb75;
                                                            }
                                                            void * t1293 = F.l0;
                                                            void * t1294 = (void *)(((uint8_t *)t1293) + 112);
                                                            void * t1295 = F.l6;
                                                            void * t1296 = F.l12;
                                                            uint32_t t1297 = GM_LD(uint32_t, (((uint8_t *)t1296) + 8));
                                                            uint64_t t1298 = GM_LD(uint64_t, (((uint8_t *)t1295) + (uintptr_t)t1297 * 8));
                                                            void * t1299 = F.l12;
                                                            uint32_t t1300 = GM_LD(uint32_t, (((uint8_t *)t1299) + 12));
                                                            uint64_t t1301 = (uint64_t)t1300;
                                                            uint64_t r1302; bool o1303 = __builtin_add_overflow(t1298, t1301, &r1302);
                                                            uint64_t t1304 = r1302;
                                                            void * t1305 = gm_f_view_qalkbv1(t1294, t1304, ((uint64_t)1ULL), ((uint8_t)0));
                                                            F.l94 = t1305;
                                                            uint8_t t1306 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l94)) != 0);
                                                            if (t1306) {
                                                                void * t1307 = GM_LD(void *, ((uint8_t *)&F.l94));
                                                                F.l17 = t1307;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1308 = F.l6;
                                                            void * t1309 = F.l12;
                                                            uint32_t t1310 = GM_LD(uint32_t, (((uint8_t *)t1309) + 4));
                                                            void * t1311 = F.l17;
                                                            uint64_t t1312 = gm_f_ld1_adb1ani(t1311);
                                                            GM_ST(uint64_t, (((uint8_t *)t1308) + (uintptr_t)t1310 * 8), t1312);
                                                            goto gm_lb9;
                                                        }
gm_lb75:;
                                                        {
                                                            uint8_t t1313 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1314 = (uint8_t)(t1313 == ((uint8_t)68ULL));
                                                            if (!t1314) {
                                                                goto gm_lb76;
                                                            }
                                                            void * t1315 = F.l0;
                                                            void * t1316 = F.l6;
                                                            void * t1317 = F.l12;
                                                            uint32_t t1318 = GM_LD(uint32_t, (((uint8_t *)t1317) + 8));
                                                            uint64_t t1319 = GM_LD(uint64_t, (((uint8_t *)t1316) + (uintptr_t)t1318 * 8));
                                                            void * t1320 = F.l12;
                                                            uint32_t t1321 = GM_LD(uint32_t, (((uint8_t *)t1320) + 12));
                                                            uint64_t t1322 = (uint64_t)t1321;
                                                            uint64_t r1323; bool o1324 = __builtin_add_overflow(t1319, t1322, &r1323);
                                                            uint64_t t1325 = r1323;
                                                            void * t1326 = F.l12;
                                                            uint16_t t1327 = GM_LD(uint16_t, (((uint8_t *)t1326) + 2));
                                                            uint64_t t1328 = (uint64_t)t1327;
                                                            void * t1329 = gm_f_vm_view_fo2var1(t1315, t1325, ((uint64_t)2ULL), t1328, ((uint8_t)0));
                                                            F.l95 = t1329;
                                                            uint8_t t1330 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l95)) != 0);
                                                            if (t1330) {
                                                                void * t1331 = GM_LD(void *, ((uint8_t *)&F.l95));
                                                                F.l18 = t1331;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1332 = F.l6;
                                                            void * t1333 = F.l12;
                                                            uint32_t t1334 = GM_LD(uint32_t, (((uint8_t *)t1333) + 4));
                                                            void * t1335 = F.l18;
                                                            uint64_t t1336 = gm_f_ld2_gce8h7a(t1335);
                                                            GM_ST(uint64_t, (((uint8_t *)t1332) + (uintptr_t)t1334 * 8), t1336);
                                                            goto gm_lb9;
                                                        }
gm_lb76:;
                                                        {
                                                            uint8_t t1337 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1338 = (uint8_t)(t1337 == ((uint8_t)69ULL));
                                                            if (!t1338) {
                                                                goto gm_lb77;
                                                            }
                                                            void * t1339 = F.l0;
                                                            void * t1340 = F.l6;
                                                            void * t1341 = F.l12;
                                                            uint32_t t1342 = GM_LD(uint32_t, (((uint8_t *)t1341) + 8));
                                                            uint64_t t1343 = GM_LD(uint64_t, (((uint8_t *)t1340) + (uintptr_t)t1342 * 8));
                                                            void * t1344 = F.l12;
                                                            uint32_t t1345 = GM_LD(uint32_t, (((uint8_t *)t1344) + 12));
                                                            uint64_t t1346 = (uint64_t)t1345;
                                                            uint64_t r1347; bool o1348 = __builtin_add_overflow(t1343, t1346, &r1347);
                                                            uint64_t t1349 = r1347;
                                                            void * t1350 = F.l12;
                                                            uint16_t t1351 = GM_LD(uint16_t, (((uint8_t *)t1350) + 2));
                                                            uint64_t t1352 = (uint64_t)t1351;
                                                            void * t1353 = gm_f_vm_view_fo2var1(t1339, t1349, ((uint64_t)4ULL), t1352, ((uint8_t)0));
                                                            F.l96 = t1353;
                                                            uint8_t t1354 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l96)) != 0);
                                                            if (t1354) {
                                                                void * t1355 = GM_LD(void *, ((uint8_t *)&F.l96));
                                                                F.l19 = t1355;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1356 = F.l6;
                                                            void * t1357 = F.l12;
                                                            uint32_t t1358 = GM_LD(uint32_t, (((uint8_t *)t1357) + 4));
                                                            void * t1359 = F.l19;
                                                            uint64_t t1360 = gm_f_ld4_lj8nmpt(t1359);
                                                            GM_ST(uint64_t, (((uint8_t *)t1356) + (uintptr_t)t1358 * 8), t1360);
                                                            goto gm_lb9;
                                                        }
gm_lb77:;
                                                        {
                                                            uint8_t t1361 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1362 = (uint8_t)(t1361 == ((uint8_t)70ULL));
                                                            if (!t1362) {
                                                                goto gm_lb78;
                                                            }
                                                            void * t1363 = F.l0;
                                                            void * t1364 = F.l6;
                                                            void * t1365 = F.l12;
                                                            uint32_t t1366 = GM_LD(uint32_t, (((uint8_t *)t1365) + 8));
                                                            uint64_t t1367 = GM_LD(uint64_t, (((uint8_t *)t1364) + (uintptr_t)t1366 * 8));
                                                            void * t1368 = F.l12;
                                                            uint32_t t1369 = GM_LD(uint32_t, (((uint8_t *)t1368) + 12));
                                                            uint64_t t1370 = (uint64_t)t1369;
                                                            uint64_t r1371; bool o1372 = __builtin_add_overflow(t1367, t1370, &r1371);
                                                            uint64_t t1373 = r1371;
                                                            void * t1374 = F.l12;
                                                            uint16_t t1375 = GM_LD(uint16_t, (((uint8_t *)t1374) + 2));
                                                            uint64_t t1376 = (uint64_t)t1375;
                                                            void * t1377 = gm_f_vm_view_fo2var1(t1363, t1373, ((uint64_t)8ULL), t1376, ((uint8_t)0));
                                                            F.l97 = t1377;
                                                            uint8_t t1378 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l97)) != 0);
                                                            if (t1378) {
                                                                void * t1379 = GM_LD(void *, ((uint8_t *)&F.l97));
                                                                F.l20 = t1379;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1380 = F.l6;
                                                            void * t1381 = F.l12;
                                                            uint32_t t1382 = GM_LD(uint32_t, (((uint8_t *)t1381) + 4));
                                                            void * t1383 = F.l20;
                                                            uint64_t t1384 = gm_f_ld8_ecs41ho(t1383);
                                                            GM_ST(uint64_t, (((uint8_t *)t1380) + (uintptr_t)t1382 * 8), t1384);
                                                            goto gm_lb9;
                                                        }
gm_lb78:;
                                                        {
                                                            uint8_t t1385 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1386 = (uint8_t)(t1385 == ((uint8_t)71ULL));
                                                            if (!t1386) {
                                                                goto gm_lb79;
                                                            }
                                                            void * t1387 = F.l0;
                                                            void * t1388 = (void *)(((uint8_t *)t1387) + 112);
                                                            void * t1389 = F.l6;
                                                            void * t1390 = F.l12;
                                                            uint32_t t1391 = GM_LD(uint32_t, (((uint8_t *)t1390) + 4));
                                                            uint64_t t1392 = GM_LD(uint64_t, (((uint8_t *)t1389) + (uintptr_t)t1391 * 8));
                                                            void * t1393 = F.l12;
                                                            uint32_t t1394 = GM_LD(uint32_t, (((uint8_t *)t1393) + 12));
                                                            uint64_t t1395 = (uint64_t)t1394;
                                                            uint64_t r1396; bool o1397 = __builtin_add_overflow(t1392, t1395, &r1396);
                                                            uint64_t t1398 = r1396;
                                                            void * t1399 = gm_f_view_qalkbv1(t1388, t1398, ((uint64_t)1ULL), ((uint8_t)1));
                                                            F.l98 = t1399;
                                                            uint8_t t1400 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l98)) != 0);
                                                            if (t1400) {
                                                                void * t1401 = GM_LD(void *, ((uint8_t *)&F.l98));
                                                                F.l21 = t1401;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1402 = F.l21;
                                                            void * t1403 = F.l6;
                                                            void * t1404 = F.l12;
                                                            uint32_t t1405 = GM_LD(uint32_t, (((uint8_t *)t1404) + 8));
                                                            uint64_t t1406 = GM_LD(uint64_t, (((uint8_t *)t1403) + (uintptr_t)t1405 * 8));
                                                            gm_f_st1_aqrj474(t1402, t1406);
                                                            goto gm_lb9;
                                                        }
gm_lb79:;
                                                        {
                                                            uint8_t t1407 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1408 = (uint8_t)(t1407 == ((uint8_t)72ULL));
                                                            if (!t1408) {
                                                                goto gm_lb80;
                                                            }
                                                            void * t1409 = F.l0;
                                                            void * t1410 = F.l6;
                                                            void * t1411 = F.l12;
                                                            uint32_t t1412 = GM_LD(uint32_t, (((uint8_t *)t1411) + 4));
                                                            uint64_t t1413 = GM_LD(uint64_t, (((uint8_t *)t1410) + (uintptr_t)t1412 * 8));
                                                            void * t1414 = F.l12;
                                                            uint32_t t1415 = GM_LD(uint32_t, (((uint8_t *)t1414) + 12));
                                                            uint64_t t1416 = (uint64_t)t1415;
                                                            uint64_t r1417; bool o1418 = __builtin_add_overflow(t1413, t1416, &r1417);
                                                            uint64_t t1419 = r1417;
                                                            void * t1420 = F.l12;
                                                            uint16_t t1421 = GM_LD(uint16_t, (((uint8_t *)t1420) + 2));
                                                            uint64_t t1422 = (uint64_t)t1421;
                                                            void * t1423 = gm_f_vm_view_fo2var1(t1409, t1419, ((uint64_t)2ULL), t1422, ((uint8_t)1));
                                                            F.l99 = t1423;
                                                            uint8_t t1424 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l99)) != 0);
                                                            if (t1424) {
                                                                void * t1425 = GM_LD(void *, ((uint8_t *)&F.l99));
                                                                F.l22 = t1425;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1426 = F.l22;
                                                            void * t1427 = F.l6;
                                                            void * t1428 = F.l12;
                                                            uint32_t t1429 = GM_LD(uint32_t, (((uint8_t *)t1428) + 8));
                                                            uint64_t t1430 = GM_LD(uint64_t, (((uint8_t *)t1427) + (uintptr_t)t1429 * 8));
                                                            gm_f_st2_lkdmkcq(t1426, t1430);
                                                            goto gm_lb9;
                                                        }
gm_lb80:;
                                                        {
                                                            uint8_t t1431 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1432 = (uint8_t)(t1431 == ((uint8_t)73ULL));
                                                            if (!t1432) {
                                                                goto gm_lb81;
                                                            }
                                                            void * t1433 = F.l0;
                                                            void * t1434 = F.l6;
                                                            void * t1435 = F.l12;
                                                            uint32_t t1436 = GM_LD(uint32_t, (((uint8_t *)t1435) + 4));
                                                            uint64_t t1437 = GM_LD(uint64_t, (((uint8_t *)t1434) + (uintptr_t)t1436 * 8));
                                                            void * t1438 = F.l12;
                                                            uint32_t t1439 = GM_LD(uint32_t, (((uint8_t *)t1438) + 12));
                                                            uint64_t t1440 = (uint64_t)t1439;
                                                            uint64_t r1441; bool o1442 = __builtin_add_overflow(t1437, t1440, &r1441);
                                                            uint64_t t1443 = r1441;
                                                            void * t1444 = F.l12;
                                                            uint16_t t1445 = GM_LD(uint16_t, (((uint8_t *)t1444) + 2));
                                                            uint64_t t1446 = (uint64_t)t1445;
                                                            void * t1447 = gm_f_vm_view_fo2var1(t1433, t1443, ((uint64_t)4ULL), t1446, ((uint8_t)1));
                                                            F.l100 = t1447;
                                                            uint8_t t1448 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l100)) != 0);
                                                            if (t1448) {
                                                                void * t1449 = GM_LD(void *, ((uint8_t *)&F.l100));
                                                                F.l23 = t1449;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1450 = F.l23;
                                                            void * t1451 = F.l6;
                                                            void * t1452 = F.l12;
                                                            uint32_t t1453 = GM_LD(uint32_t, (((uint8_t *)t1452) + 8));
                                                            uint64_t t1454 = GM_LD(uint64_t, (((uint8_t *)t1451) + (uintptr_t)t1453 * 8));
                                                            gm_f_st4_38u38jn(t1450, t1454);
                                                            goto gm_lb9;
                                                        }
gm_lb81:;
                                                        {
                                                            uint8_t t1455 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1456 = (uint8_t)(t1455 == ((uint8_t)74ULL));
                                                            if (!t1456) {
                                                                goto gm_lb82;
                                                            }
                                                            void * t1457 = F.l0;
                                                            void * t1458 = F.l6;
                                                            void * t1459 = F.l12;
                                                            uint32_t t1460 = GM_LD(uint32_t, (((uint8_t *)t1459) + 4));
                                                            uint64_t t1461 = GM_LD(uint64_t, (((uint8_t *)t1458) + (uintptr_t)t1460 * 8));
                                                            void * t1462 = F.l12;
                                                            uint32_t t1463 = GM_LD(uint32_t, (((uint8_t *)t1462) + 12));
                                                            uint64_t t1464 = (uint64_t)t1463;
                                                            uint64_t r1465; bool o1466 = __builtin_add_overflow(t1461, t1464, &r1465);
                                                            uint64_t t1467 = r1465;
                                                            void * t1468 = F.l12;
                                                            uint16_t t1469 = GM_LD(uint16_t, (((uint8_t *)t1468) + 2));
                                                            uint64_t t1470 = (uint64_t)t1469;
                                                            void * t1471 = gm_f_vm_view_fo2var1(t1457, t1467, ((uint64_t)8ULL), t1470, ((uint8_t)1));
                                                            F.l101 = t1471;
                                                            uint8_t t1472 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l101)) != 0);
                                                            if (t1472) {
                                                                void * t1473 = GM_LD(void *, ((uint8_t *)&F.l101));
                                                                F.l24 = t1473;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1474 = F.l24;
                                                            void * t1475 = F.l6;
                                                            void * t1476 = F.l12;
                                                            uint32_t t1477 = GM_LD(uint32_t, (((uint8_t *)t1476) + 8));
                                                            uint64_t t1478 = GM_LD(uint64_t, (((uint8_t *)t1475) + (uintptr_t)t1477 * 8));
                                                            gm_f_st8_6aops52(t1474, t1478);
                                                            goto gm_lb9;
                                                        }
gm_lb82:;
                                                        {
                                                            {
                                                                {
                                                                    uint8_t t1479 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t1480 = (uint8_t)(t1479 == ((uint8_t)75ULL));
                                                                    if (!t1480) {
                                                                        goto gm_lb85;
                                                                    }
                                                                    goto gm_lb84;
                                                                }
gm_lb85:;
                                                                {
                                                                    uint8_t t1481 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t1482 = (uint8_t)(t1481 == ((uint8_t)77ULL));
                                                                    if (!t1482) {
                                                                        goto gm_lb86;
                                                                    }
                                                                    goto gm_lb84;
                                                                }
gm_lb86:;
                                                                goto gm_lb83;
                                                            }
gm_lb84:;
                                                            void * t1483 = F.l6;
                                                            void * t1484 = F.l12;
                                                            uint32_t t1485 = GM_LD(uint32_t, (((uint8_t *)t1484) + 12));
                                                            uint64_t t1486 = GM_LD(uint64_t, (((uint8_t *)t1483) + (uintptr_t)t1485 * 8));
                                                            F.l25 = t1486;
                                                            {
                                                                {
                                                                    void * t1487 = F.l12;
                                                                    gm_t9qkh0rsooc8d t1488 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t1487));
                                                                    uint8_t t1489 = GM_LD(uint8_t, (((uint8_t *)&t1488) + 0));
                                                                    uint8_t t1490 = (uint8_t)((t1489 == ((uint8_t)75ULL)));
                                                                    if (!t1490) {
                                                                        goto gm_lb88;
                                                                    }
                                                                    uint64_t t1491 = F.l25;
                                                                    void * t1492 = F.l6;
                                                                    void * t1493 = F.l12;
                                                                    uint32_t t1494 = GM_LD(uint32_t, (((uint8_t *)t1493) + 8));
                                                                    uint64_t t1495 = (uint64_t)t1494;
                                                                    uint64_t r1496; bool o1497 = __builtin_add_overflow(t1495, ((uint64_t)1ULL), &r1496);
                                                                    if (o1497) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 445, 55);
                                                                    uint64_t t1498 = r1496;
                                                                    uint64_t t1499 = GM_LD(uint64_t, (((uint8_t *)t1492) + (uintptr_t)t1498 * 8));
                                                                    uint8_t t1500 = (t1491 >= t1499);
                                                                    if (!t1500) {
                                                                        goto gm_lb88;
                                                                    }
                                                                    goto gm_lb6;
                                                                }
gm_lb88:;
                                                            }
gm_lb87:;
                                                            void * t1501 = F.l0;
                                                            void * t1502 = F.l6;
                                                            void * t1503 = F.l12;
                                                            uint32_t t1504 = GM_LD(uint32_t, (((uint8_t *)t1503) + 8));
                                                            uint64_t t1505 = GM_LD(uint64_t, (((uint8_t *)t1502) + (uintptr_t)t1504 * 8));
                                                            uint64_t t1506 = F.l25;
                                                            void * t1507 = F.l12;
                                                            uint16_t t1508 = GM_LD(uint16_t, (((uint8_t *)t1507) + 2));
                                                            uint64_t t1509 = (uint64_t)t1508;
                                                            uint64_t r1510; bool o1511 = __builtin_mul_overflow(t1506, t1509, &r1510);
                                                            uint64_t t1512 = r1510;
                                                            uint64_t r1513; bool o1514 = __builtin_add_overflow(t1505, t1512, &r1513);
                                                            uint64_t t1515 = r1513;
                                                            void * t1516 = F.l12;
                                                            uint8_t t1517 = GM_LD(uint8_t, (((uint8_t *)t1516) + 1));
                                                            uint64_t t1518 = (uint64_t)t1517;
                                                            void * t1519 = F.l12;
                                                            uint8_t t1520 = GM_LD(uint8_t, (((uint8_t *)t1519) + 1));
                                                            uint64_t t1521 = (uint64_t)t1520;
                                                            void * t1522 = gm_f_vm_view_fo2var1(t1501, t1515, t1518, t1521, ((uint8_t)0));
                                                            F.l102 = t1522;
                                                            uint8_t t1523 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l102)) != 0);
                                                            if (t1523) {
                                                                void * t1524 = GM_LD(void *, ((uint8_t *)&F.l102));
                                                                F.l26 = t1524;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1525 = F.l6;
                                                            void * t1526 = F.l12;
                                                            uint32_t t1527 = GM_LD(uint32_t, (((uint8_t *)t1526) + 4));
                                                            void * t1528 = F.l26;
                                                            void * t1529 = F.l12;
                                                            uint8_t t1530 = GM_LD(uint8_t, (((uint8_t *)t1529) + 1));
                                                            uint64_t t1531 = gm_f_ldn_94iknnm(t1528, t1530);
                                                            GM_ST(uint64_t, (((uint8_t *)t1525) + (uintptr_t)t1527 * 8), t1531);
                                                            goto gm_lb9;
                                                        }
gm_lb83:;
                                                        {
                                                            {
                                                                {
                                                                    uint8_t t1532 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t1533 = (uint8_t)(t1532 == ((uint8_t)76ULL));
                                                                    if (!t1533) {
                                                                        goto gm_lb91;
                                                                    }
                                                                    goto gm_lb90;
                                                                }
gm_lb91:;
                                                                {
                                                                    uint8_t t1534 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t1535 = (uint8_t)(t1534 == ((uint8_t)78ULL));
                                                                    if (!t1535) {
                                                                        goto gm_lb92;
                                                                    }
                                                                    goto gm_lb90;
                                                                }
gm_lb92:;
                                                                goto gm_lb89;
                                                            }
gm_lb90:;
                                                            void * t1536 = F.l6;
                                                            void * t1537 = F.l12;
                                                            uint32_t t1538 = GM_LD(uint32_t, (((uint8_t *)t1537) + 12));
                                                            uint64_t t1539 = GM_LD(uint64_t, (((uint8_t *)t1536) + (uintptr_t)t1538 * 8));
                                                            F.l27 = t1539;
                                                            {
                                                                {
                                                                    void * t1540 = F.l12;
                                                                    gm_t9qkh0rsooc8d t1541 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t1540));
                                                                    uint8_t t1542 = GM_LD(uint8_t, (((uint8_t *)&t1541) + 0));
                                                                    uint8_t t1543 = (uint8_t)((t1542 == ((uint8_t)76ULL)));
                                                                    if (!t1543) {
                                                                        goto gm_lb94;
                                                                    }
                                                                    uint64_t t1544 = F.l27;
                                                                    void * t1545 = F.l6;
                                                                    void * t1546 = F.l12;
                                                                    uint32_t t1547 = GM_LD(uint32_t, (((uint8_t *)t1546) + 4));
                                                                    uint64_t t1548 = (uint64_t)t1547;
                                                                    uint64_t r1549; bool o1550 = __builtin_add_overflow(t1548, ((uint64_t)1ULL), &r1549);
                                                                    if (o1550) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 451, 55);
                                                                    uint64_t t1551 = r1549;
                                                                    uint64_t t1552 = GM_LD(uint64_t, (((uint8_t *)t1545) + (uintptr_t)t1551 * 8));
                                                                    uint8_t t1553 = (t1544 >= t1552);
                                                                    if (!t1553) {
                                                                        goto gm_lb94;
                                                                    }
                                                                    goto gm_lb6;
                                                                }
gm_lb94:;
                                                            }
gm_lb93:;
                                                            void * t1554 = F.l0;
                                                            void * t1555 = F.l6;
                                                            void * t1556 = F.l12;
                                                            uint32_t t1557 = GM_LD(uint32_t, (((uint8_t *)t1556) + 4));
                                                            uint64_t t1558 = GM_LD(uint64_t, (((uint8_t *)t1555) + (uintptr_t)t1557 * 8));
                                                            uint64_t t1559 = F.l27;
                                                            void * t1560 = F.l12;
                                                            uint16_t t1561 = GM_LD(uint16_t, (((uint8_t *)t1560) + 2));
                                                            uint64_t t1562 = (uint64_t)t1561;
                                                            uint64_t r1563; bool o1564 = __builtin_mul_overflow(t1559, t1562, &r1563);
                                                            uint64_t t1565 = r1563;
                                                            uint64_t r1566; bool o1567 = __builtin_add_overflow(t1558, t1565, &r1566);
                                                            uint64_t t1568 = r1566;
                                                            void * t1569 = F.l12;
                                                            uint8_t t1570 = GM_LD(uint8_t, (((uint8_t *)t1569) + 1));
                                                            uint64_t t1571 = (uint64_t)t1570;
                                                            void * t1572 = F.l12;
                                                            uint8_t t1573 = GM_LD(uint8_t, (((uint8_t *)t1572) + 1));
                                                            uint64_t t1574 = (uint64_t)t1573;
                                                            void * t1575 = gm_f_vm_view_fo2var1(t1554, t1568, t1571, t1574, ((uint8_t)1));
                                                            F.l103 = t1575;
                                                            uint8_t t1576 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l103)) != 0);
                                                            if (t1576) {
                                                                void * t1577 = GM_LD(void *, ((uint8_t *)&F.l103));
                                                                F.l28 = t1577;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1578 = F.l28;
                                                            void * t1579 = F.l12;
                                                            uint8_t t1580 = GM_LD(uint8_t, (((uint8_t *)t1579) + 1));
                                                            void * t1581 = F.l6;
                                                            void * t1582 = F.l12;
                                                            uint32_t t1583 = GM_LD(uint32_t, (((uint8_t *)t1582) + 8));
                                                            uint64_t t1584 = GM_LD(uint64_t, (((uint8_t *)t1581) + (uintptr_t)t1583 * 8));
                                                            gm_f_stn_cbrtno6(t1578, t1580, t1584);
                                                            goto gm_lb9;
                                                        }
gm_lb89:;
                                                        {
                                                            uint8_t t1585 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1586 = (uint8_t)(t1585 == ((uint8_t)79ULL));
                                                            if (!t1586) {
                                                                goto gm_lb95;
                                                            }
                                                            void * t1587 = F.l6;
                                                            void * t1588 = F.l12;
                                                            uint32_t t1589 = GM_LD(uint32_t, (((uint8_t *)t1588) + 4));
                                                            void * t1590 = F.l6;
                                                            void * t1591 = F.l12;
                                                            uint32_t t1592 = GM_LD(uint32_t, (((uint8_t *)t1591) + 4));
                                                            uint64_t t1593 = GM_LD(uint64_t, (((uint8_t *)t1590) + (uintptr_t)t1592 * 8));
                                                            void * t1594 = F.l6;
                                                            void * t1595 = F.l12;
                                                            uint32_t t1596 = GM_LD(uint32_t, (((uint8_t *)t1595) + 8));
                                                            uint64_t t1597 = GM_LD(uint64_t, (((uint8_t *)t1594) + (uintptr_t)t1596 * 8));
                                                            void * t1598 = F.l12;
                                                            uint32_t t1599 = GM_LD(uint32_t, (((uint8_t *)t1598) + 12));
                                                            uint64_t t1600 = (uint64_t)t1599;
                                                            uint64_t r1601; bool o1602 = __builtin_mul_overflow(t1597, t1600, &r1601);
                                                            uint64_t t1603 = r1601;
                                                            uint64_t r1604; bool o1605 = __builtin_add_overflow(t1593, t1603, &r1604);
                                                            uint64_t t1606 = r1604;
                                                            GM_ST(uint64_t, (((uint8_t *)t1587) + (uintptr_t)t1589 * 8), t1606);
                                                            goto gm_lb9;
                                                        }
gm_lb95:;
                                                        {
                                                            uint8_t t1607 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1608 = (uint8_t)(t1607 == ((uint8_t)80ULL));
                                                            if (!t1608) {
                                                                goto gm_lb96;
                                                            }
                                                            void * t1609 = F.l6;
                                                            void * t1610 = F.l12;
                                                            uint32_t t1611 = GM_LD(uint32_t, (((uint8_t *)t1610) + 12));
                                                            uint64_t t1612 = GM_LD(uint64_t, (((uint8_t *)t1609) + (uintptr_t)t1611 * 8));
                                                            F.l29 = t1612;
                                                            uint64_t t1613 = F.l29;
                                                            void * t1614 = F.l12;
                                                            uint16_t t1615 = GM_LD(uint16_t, (((uint8_t *)t1614) + 2));
                                                            uint64_t t1616 = (uint64_t)t1615;
                                                            uint8_t t1617 = (t1613 >= t1616);
                                                            if (t1617) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1618 = F.l6;
                                                            void * t1619 = F.l12;
                                                            uint32_t t1620 = GM_LD(uint32_t, (((uint8_t *)t1619) + 4));
                                                            void * t1621 = F.l6;
                                                            void * t1622 = F.l12;
                                                            uint32_t t1623 = GM_LD(uint32_t, (((uint8_t *)t1622) + 8));
                                                            uint64_t t1624 = GM_LD(uint64_t, (((uint8_t *)t1621) + (uintptr_t)t1623 * 8));
                                                            uint64_t t1625 = F.l29;
                                                            unsigned __int128 n1626 = (unsigned __int128)t1625;
                                                            if (n1626 >= 64) gm_trap_shift((uint64_t)n1626, "u64", gm_srcgc0h5so8ul3j, 459, 33);
                                                            uint64_t t1627 = (uint64_t)(t1624 >> (int)n1626);
                                                            GM_ST(uint64_t, (((uint8_t *)t1618) + (uintptr_t)t1620 * 8), t1627);
                                                            goto gm_lb9;
                                                        }
gm_lb96:;
                                                        {
                                                            uint8_t t1628 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1629 = (uint8_t)(t1628 == ((uint8_t)81ULL));
                                                            if (!t1629) {
                                                                goto gm_lb97;
                                                            }
                                                            void * t1630 = F.l6;
                                                            void * t1631 = F.l12;
                                                            uint32_t t1632 = GM_LD(uint32_t, (((uint8_t *)t1631) + 12));
                                                            uint64_t t1633 = GM_LD(uint64_t, (((uint8_t *)t1630) + (uintptr_t)t1632 * 8));
                                                            F.l30 = t1633;
                                                            uint64_t t1634 = F.l30;
                                                            void * t1635 = F.l12;
                                                            uint16_t t1636 = GM_LD(uint16_t, (((uint8_t *)t1635) + 2));
                                                            uint64_t t1637 = (uint64_t)t1636;
                                                            uint8_t t1638 = (t1634 >= t1637);
                                                            if (t1638) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1639 = F.l6;
                                                            void * t1640 = F.l12;
                                                            uint32_t t1641 = GM_LD(uint32_t, (((uint8_t *)t1640) + 4));
                                                            void * t1642 = F.l6;
                                                            void * t1643 = F.l12;
                                                            uint32_t t1644 = GM_LD(uint32_t, (((uint8_t *)t1643) + 8));
                                                            uint64_t t1645 = GM_LD(uint64_t, (((uint8_t *)t1642) + (uintptr_t)t1644 * 8));
                                                            void * t1646 = F.l12;
                                                            uint16_t t1647 = GM_LD(uint16_t, (((uint8_t *)t1646) + 2));
                                                            uint32_t t1648 = (uint32_t)t1647;
                                                            int64_t t1649 = gm_f_sext_g6f00aa(t1645, t1648);
                                                            uint64_t t1650 = F.l30;
                                                            uint32_t t1651 = (uint32_t)t1650;
                                                            unsigned __int128 n1652 = (unsigned __int128)t1651;
                                                            if (n1652 >= 64) gm_trap_shift((uint64_t)n1652, "i64", gm_srcgc0h5so8ul3j, 464, 34);
                                                            int64_t t1653 = (int64_t)(t1649 >> (int)n1652);
                                                            uint64_t t1654;
                                                            memset(&t1654, 0, sizeof t1654); memcpy(&t1654, ((uint8_t *)&t1653), sizeof t1654 < 8 ? sizeof t1654 : 8);
                                                            void * t1655 = F.l12;
                                                            uint16_t t1656 = GM_LD(uint16_t, (((uint8_t *)t1655) + 2));
                                                            uint32_t t1657 = (uint32_t)t1656;
                                                            uint64_t t1658 = gm_f_mask64_vvoc1f6(t1657);
                                                            uint64_t t1659 = (uint64_t)(t1654 & t1658);
                                                            GM_ST(uint64_t, (((uint8_t *)t1639) + (uintptr_t)t1641 * 8), t1659);
                                                            goto gm_lb9;
                                                        }
gm_lb97:;
                                                    }
                                                    {
                                                        {
                                                            uint8_t t1660 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1661 = (uint8_t)(t1660 == ((uint8_t)82ULL));
                                                            if (!t1661) {
                                                                goto gm_lb98;
                                                            }
                                                            void * t1662 = F.l6;
                                                            void * t1663 = F.l12;
                                                            uint32_t t1664 = GM_LD(uint32_t, (((uint8_t *)t1663) + 12));
                                                            uint64_t t1665 = GM_LD(uint64_t, (((uint8_t *)t1662) + (uintptr_t)t1664 * 8));
                                                            F.l31 = t1665;
                                                            uint64_t t1666 = F.l31;
                                                            void * t1667 = F.l12;
                                                            uint16_t t1668 = GM_LD(uint16_t, (((uint8_t *)t1667) + 2));
                                                            uint64_t t1669 = (uint64_t)t1668;
                                                            uint8_t t1670 = (t1666 >= t1669);
                                                            if (t1670) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1671 = F.l6;
                                                            void * t1672 = F.l12;
                                                            uint32_t t1673 = GM_LD(uint32_t, (((uint8_t *)t1672) + 4));
                                                            void * t1674 = F.l6;
                                                            void * t1675 = F.l12;
                                                            uint32_t t1676 = GM_LD(uint32_t, (((uint8_t *)t1675) + 8));
                                                            uint64_t t1677 = GM_LD(uint64_t, (((uint8_t *)t1674) + (uintptr_t)t1676 * 8));
                                                            uint64_t t1678 = F.l31;
                                                            unsigned __int128 n1679 = (unsigned __int128)t1678;
                                                            if (n1679 >= 64) gm_trap_shift((uint64_t)n1679, "u64", gm_srcgc0h5so8ul3j, 469, 34);
                                                            uint64_t r1680 = (uint64_t)((uint64_t)t1677 << (int)n1679);
                                                            bool o1681 = (uint64_t)(r1680 >> (int)n1679) != t1677;
                                                            uint64_t t1682 = r1680;
                                                            void * t1683 = F.l12;
                                                            uint16_t t1684 = GM_LD(uint16_t, (((uint8_t *)t1683) + 2));
                                                            uint32_t t1685 = (uint32_t)t1684;
                                                            uint64_t t1686 = gm_f_mask64_vvoc1f6(t1685);
                                                            uint64_t t1687 = (uint64_t)(t1682 & t1686);
                                                            GM_ST(uint64_t, (((uint8_t *)t1671) + (uintptr_t)t1673 * 8), t1687);
                                                            goto gm_lb9;
                                                        }
gm_lb98:;
                                                        {
                                                            uint8_t t1688 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1689 = (uint8_t)(t1688 == ((uint8_t)83ULL));
                                                            if (!t1689) {
                                                                goto gm_lb99;
                                                            }
                                                            void * t1690 = F.l6;
                                                            void * t1691 = F.l12;
                                                            uint32_t t1692 = GM_LD(uint32_t, (((uint8_t *)t1691) + 12));
                                                            uint64_t t1693 = GM_LD(uint64_t, (((uint8_t *)t1690) + (uintptr_t)t1692 * 8));
                                                            F.l32 = t1693;
                                                            uint64_t t1694 = F.l32;
                                                            void * t1695 = F.l12;
                                                            uint16_t t1696 = GM_LD(uint16_t, (((uint8_t *)t1695) + 2));
                                                            uint64_t t1697 = (uint64_t)t1696;
                                                            uint8_t t1698 = (t1694 >= t1697);
                                                            if (t1698) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1699 = F.l6;
                                                            void * t1700 = F.l12;
                                                            uint32_t t1701 = GM_LD(uint32_t, (((uint8_t *)t1700) + 8));
                                                            uint64_t t1702 = GM_LD(uint64_t, (((uint8_t *)t1699) + (uintptr_t)t1701 * 8));
                                                            F.l33 = t1702;
                                                            uint64_t t1703 = F.l33;
                                                            uint64_t t1704 = F.l32;
                                                            unsigned __int128 n1705 = (unsigned __int128)t1704;
                                                            if (n1705 >= 64) gm_trap_shift((uint64_t)n1705, "u64", gm_srcgc0h5so8ul3j, 475, 29);
                                                            uint64_t r1706 = (uint64_t)((uint64_t)t1703 << (int)n1705);
                                                            bool o1707 = (uint64_t)(r1706 >> (int)n1705) != t1703;
                                                            uint64_t t1708 = r1706;
                                                            void * t1709 = F.l12;
                                                            uint16_t t1710 = GM_LD(uint16_t, (((uint8_t *)t1709) + 2));
                                                            uint32_t t1711 = (uint32_t)t1710;
                                                            uint64_t t1712 = gm_f_mask64_vvoc1f6(t1711);
                                                            uint64_t t1713 = (uint64_t)(t1708 & t1712);
                                                            F.l34 = t1713;
                                                            uint64_t t1714 = F.l34;
                                                            uint64_t t1715 = F.l32;
                                                            unsigned __int128 n1716 = (unsigned __int128)t1715;
                                                            if (n1716 >= 64) gm_trap_shift((uint64_t)n1716, "u64", gm_srcgc0h5so8ul3j, 476, 25);
                                                            uint64_t t1717 = (uint64_t)(t1714 >> (int)n1716);
                                                            uint64_t t1718 = F.l33;
                                                            uint8_t t1719 = (!(t1717 == t1718));
                                                            if (t1719) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1720 = F.l6;
                                                            void * t1721 = F.l12;
                                                            uint32_t t1722 = GM_LD(uint32_t, (((uint8_t *)t1721) + 4));
                                                            uint64_t t1723 = F.l34;
                                                            GM_ST(uint64_t, (((uint8_t *)t1720) + (uintptr_t)t1722 * 8), t1723);
                                                            goto gm_lb9;
                                                        }
gm_lb99:;
                                                        {
                                                            uint8_t t1724 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1725 = (uint8_t)(t1724 == ((uint8_t)84ULL));
                                                            if (!t1725) {
                                                                goto gm_lb100;
                                                            }
                                                            void * t1726 = F.l6;
                                                            void * t1727 = F.l12;
                                                            uint32_t t1728 = GM_LD(uint32_t, (((uint8_t *)t1727) + 12));
                                                            uint64_t t1729 = GM_LD(uint64_t, (((uint8_t *)t1726) + (uintptr_t)t1728 * 8));
                                                            F.l35 = t1729;
                                                            uint64_t t1730 = F.l35;
                                                            uint8_t t1731 = ((t1730 == ((uint64_t)0ULL)));
                                                            if (t1731) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1732 = F.l6;
                                                            void * t1733 = F.l12;
                                                            uint32_t t1734 = GM_LD(uint32_t, (((uint8_t *)t1733) + 4));
                                                            void * t1735 = F.l6;
                                                            void * t1736 = F.l12;
                                                            uint32_t t1737 = GM_LD(uint32_t, (((uint8_t *)t1736) + 8));
                                                            uint64_t t1738 = GM_LD(uint64_t, (((uint8_t *)t1735) + (uintptr_t)t1737 * 8));
                                                            uint64_t t1739 = F.l35;
                                                            if (t1739 == 0) gm_trap("division by zero", gm_srcgc0h5so8ul3j, 482, 33);
                                                            uint64_t t1740 = (uint64_t)(t1738 / t1739);
                                                            GM_ST(uint64_t, (((uint8_t *)t1732) + (uintptr_t)t1734 * 8), t1740);
                                                            goto gm_lb9;
                                                        }
gm_lb100:;
                                                        {
                                                            uint8_t t1741 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1742 = (uint8_t)(t1741 == ((uint8_t)85ULL));
                                                            if (!t1742) {
                                                                goto gm_lb101;
                                                            }
                                                            void * t1743 = F.l6;
                                                            void * t1744 = F.l12;
                                                            uint32_t t1745 = GM_LD(uint32_t, (((uint8_t *)t1744) + 12));
                                                            uint64_t t1746 = GM_LD(uint64_t, (((uint8_t *)t1743) + (uintptr_t)t1745 * 8));
                                                            F.l36 = t1746;
                                                            uint64_t t1747 = F.l36;
                                                            uint8_t t1748 = ((t1747 == ((uint64_t)0ULL)));
                                                            if (t1748) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1749 = F.l6;
                                                            void * t1750 = F.l12;
                                                            uint32_t t1751 = GM_LD(uint32_t, (((uint8_t *)t1750) + 4));
                                                            void * t1752 = F.l6;
                                                            void * t1753 = F.l12;
                                                            uint32_t t1754 = GM_LD(uint32_t, (((uint8_t *)t1753) + 8));
                                                            uint64_t t1755 = GM_LD(uint64_t, (((uint8_t *)t1752) + (uintptr_t)t1754 * 8));
                                                            uint64_t t1756 = F.l36;
                                                            if (t1756 == 0) gm_trap("division by zero", gm_srcgc0h5so8ul3j, 487, 33);
                                                            uint64_t t1757 = (uint64_t)(t1755 % t1756);
                                                            GM_ST(uint64_t, (((uint8_t *)t1749) + (uintptr_t)t1751 * 8), t1757);
                                                            goto gm_lb9;
                                                        }
gm_lb101:;
                                                        {
                                                            uint8_t t1758 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1759 = (uint8_t)(t1758 == ((uint8_t)86ULL));
                                                            if (!t1759) {
                                                                goto gm_lb102;
                                                            }
                                                            void * t1760 = F.l6;
                                                            void * t1761 = F.l12;
                                                            uint32_t t1762 = GM_LD(uint32_t, (((uint8_t *)t1761) + 8));
                                                            uint64_t t1763 = GM_LD(uint64_t, (((uint8_t *)t1760) + (uintptr_t)t1762 * 8));
                                                            void * t1764 = F.l12;
                                                            uint16_t t1765 = GM_LD(uint16_t, (((uint8_t *)t1764) + 2));
                                                            uint32_t t1766 = (uint32_t)t1765;
                                                            int64_t t1767 = gm_f_sext_g6f00aa(t1763, t1766);
                                                            F.l37 = t1767;
                                                            void * t1768 = F.l6;
                                                            void * t1769 = F.l12;
                                                            uint32_t t1770 = GM_LD(uint32_t, (((uint8_t *)t1769) + 12));
                                                            uint64_t t1771 = GM_LD(uint64_t, (((uint8_t *)t1768) + (uintptr_t)t1770 * 8));
                                                            void * t1772 = F.l12;
                                                            uint16_t t1773 = GM_LD(uint16_t, (((uint8_t *)t1772) + 2));
                                                            uint32_t t1774 = (uint32_t)t1773;
                                                            int64_t t1775 = gm_f_sext_g6f00aa(t1771, t1774);
                                                            F.l38 = t1775;
                                                            int64_t t1776 = F.l38;
                                                            uint8_t t1777 = ((t1776 == ((int64_t)0LL)));
                                                            if (t1777) {
                                                                F.l104 = ((uint8_t)1);
                                                            } else {
                                                                int64_t t1778 = F.l38;
                                                                uint8_t t1779 = ((t1778 == ((int64_t)-1LL)));
                                                                if (t1779) {
                                                                    int64_t t1780 = F.l37;
                                                                    void * t1781 = F.l12;
                                                                    uint16_t t1782 = GM_LD(uint16_t, (((uint8_t *)t1781) + 2));
                                                                    uint32_t t1783 = (uint32_t)t1782;
                                                                    int64_t t1784 = gm_f_lo64_91giin8(t1783);
                                                                    uint8_t t1785 = ((t1780 == t1784));
                                                                    F.l105 = t1785;
                                                                } else {
                                                                    F.l105 = ((uint8_t)0);
                                                                }
                                                                uint8_t t1786 = F.l105;
                                                                F.l104 = t1786;
                                                            }
                                                            uint8_t t1787 = F.l104;
                                                            if (t1787) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1788 = F.l6;
                                                            void * t1789 = F.l12;
                                                            uint32_t t1790 = GM_LD(uint32_t, (((uint8_t *)t1789) + 4));
                                                            int64_t t1791 = F.l37;
                                                            int64_t t1792 = F.l38;
                                                            if (t1792 == 0) gm_trap("division by zero", gm_srcgc0h5so8ul3j, 493, 34);
                                                            if (t1791 == ((int64_t)(-9223372036854775807LL - 1)) && t1792 == (int64_t)-1) gm_trap("integer overflow in `/`", gm_srcgc0h5so8ul3j, 493, 34);
                                                            int64_t t1793 = (int64_t)(t1791 / t1792);
                                                            uint64_t t1794;
                                                            memset(&t1794, 0, sizeof t1794); memcpy(&t1794, ((uint8_t *)&t1793), sizeof t1794 < 8 ? sizeof t1794 : 8);
                                                            void * t1795 = F.l12;
                                                            uint16_t t1796 = GM_LD(uint16_t, (((uint8_t *)t1795) + 2));
                                                            uint32_t t1797 = (uint32_t)t1796;
                                                            uint64_t t1798 = gm_f_mask64_vvoc1f6(t1797);
                                                            uint64_t t1799 = (uint64_t)(t1794 & t1798);
                                                            GM_ST(uint64_t, (((uint8_t *)t1788) + (uintptr_t)t1790 * 8), t1799);
                                                            goto gm_lb9;
                                                        }
gm_lb102:;
                                                        {
                                                            uint8_t t1800 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1801 = (uint8_t)(t1800 == ((uint8_t)87ULL));
                                                            if (!t1801) {
                                                                goto gm_lb103;
                                                            }
                                                            void * t1802 = F.l6;
                                                            void * t1803 = F.l12;
                                                            uint32_t t1804 = GM_LD(uint32_t, (((uint8_t *)t1803) + 8));
                                                            uint64_t t1805 = GM_LD(uint64_t, (((uint8_t *)t1802) + (uintptr_t)t1804 * 8));
                                                            void * t1806 = F.l12;
                                                            uint16_t t1807 = GM_LD(uint16_t, (((uint8_t *)t1806) + 2));
                                                            uint32_t t1808 = (uint32_t)t1807;
                                                            int64_t t1809 = gm_f_sext_g6f00aa(t1805, t1808);
                                                            F.l39 = t1809;
                                                            void * t1810 = F.l6;
                                                            void * t1811 = F.l12;
                                                            uint32_t t1812 = GM_LD(uint32_t, (((uint8_t *)t1811) + 12));
                                                            uint64_t t1813 = GM_LD(uint64_t, (((uint8_t *)t1810) + (uintptr_t)t1812 * 8));
                                                            void * t1814 = F.l12;
                                                            uint16_t t1815 = GM_LD(uint16_t, (((uint8_t *)t1814) + 2));
                                                            uint32_t t1816 = (uint32_t)t1815;
                                                            int64_t t1817 = gm_f_sext_g6f00aa(t1813, t1816);
                                                            F.l40 = t1817;
                                                            int64_t t1818 = F.l40;
                                                            uint8_t t1819 = ((t1818 == ((int64_t)0LL)));
                                                            if (t1819) {
                                                                F.l106 = ((uint8_t)1);
                                                            } else {
                                                                int64_t t1820 = F.l40;
                                                                uint8_t t1821 = ((t1820 == ((int64_t)-1LL)));
                                                                if (t1821) {
                                                                    int64_t t1822 = F.l39;
                                                                    void * t1823 = F.l12;
                                                                    uint16_t t1824 = GM_LD(uint16_t, (((uint8_t *)t1823) + 2));
                                                                    uint32_t t1825 = (uint32_t)t1824;
                                                                    int64_t t1826 = gm_f_lo64_91giin8(t1825);
                                                                    uint8_t t1827 = ((t1822 == t1826));
                                                                    F.l107 = t1827;
                                                                } else {
                                                                    F.l107 = ((uint8_t)0);
                                                                }
                                                                uint8_t t1828 = F.l107;
                                                                F.l106 = t1828;
                                                            }
                                                            uint8_t t1829 = F.l106;
                                                            if (t1829) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1830 = F.l6;
                                                            void * t1831 = F.l12;
                                                            uint32_t t1832 = GM_LD(uint32_t, (((uint8_t *)t1831) + 4));
                                                            int64_t t1833 = F.l39;
                                                            int64_t t1834 = F.l40;
                                                            if (t1834 == 0) gm_trap("division by zero", gm_srcgc0h5so8ul3j, 499, 34);
                                                            if (t1833 == ((int64_t)(-9223372036854775807LL - 1)) && t1834 == (int64_t)-1) gm_trap("integer overflow in `%`", gm_srcgc0h5so8ul3j, 499, 34);
                                                            int64_t t1835 = (int64_t)(t1833 % t1834);
                                                            uint64_t t1836;
                                                            memset(&t1836, 0, sizeof t1836); memcpy(&t1836, ((uint8_t *)&t1835), sizeof t1836 < 8 ? sizeof t1836 : 8);
                                                            void * t1837 = F.l12;
                                                            uint16_t t1838 = GM_LD(uint16_t, (((uint8_t *)t1837) + 2));
                                                            uint32_t t1839 = (uint32_t)t1838;
                                                            uint64_t t1840 = gm_f_mask64_vvoc1f6(t1839);
                                                            uint64_t t1841 = (uint64_t)(t1836 & t1840);
                                                            GM_ST(uint64_t, (((uint8_t *)t1830) + (uintptr_t)t1832 * 8), t1841);
                                                            goto gm_lb9;
                                                        }
gm_lb103:;
                                                        {
                                                            uint8_t t1842 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1843 = (uint8_t)(t1842 == ((uint8_t)88ULL));
                                                            if (!t1843) {
                                                                goto gm_lb104;
                                                            }
                                                            void * t1844 = F.l6;
                                                            void * t1845 = F.l5;
                                                            void * t1846 = GM_LD(void *, (((uint8_t *)t1845) + 8));
                                                            uint32_t t1847 = GM_LD(uint32_t, (((uint8_t *)t1846) + 88));
                                                            uint64_t t1848 = GM_LD(uint64_t, (((uint8_t *)t1844) + (uintptr_t)t1847 * 8));
                                                            uint64_t t1849 = gm_f_us_cuv01fp(t1848);
                                                            void * t1850 = GM_INT_TO_PTR(t1849);
                                                            F.l108 = t1850;
                                                            uint8_t t1851 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l108)) != 0);
                                                            if (t1851) {
                                                                void * t1852 = GM_LD(void *, ((uint8_t *)&F.l108));
                                                                F.l41 = t1852;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1853 = F.l12;
                                                            uint32_t t1854 = GM_LD(uint32_t, (((uint8_t *)t1853) + 8));
                                                            uint64_t t1855 = (uint64_t)t1854;
                                                            F.l42 = t1855;
                                                            void * t1856 = F.l41;
                                                            void * t1857 = GM_LD(void *, (((uint8_t *)t1856) + 64));
                                                            uint64_t t1858 = F.l42;
                                                            uint64_t t1859 = GM_LD(uint64_t, (((uint8_t *)t1857) + (uintptr_t)t1858 * 8));
                                                            uint8_t t1860 = (!(t1859 == ((uint64_t)0ULL)));
                                                            if (t1860) {
                                                                F.l109 = ((uint8_t)1);
                                                            } else {
                                                                void * t1861 = F.l41;
                                                                void * t1862 = GM_LD(void *, (((uint8_t *)t1861) + 16));
                                                                void * t1863 = GM_LD(void *, (((uint8_t *)t1862) + 112));
                                                                uint64_t t1864 = F.l42;
                                                                uint8_t t1865 = GM_LD(uint8_t, (((uint8_t *)t1863) + (uintptr_t)t1864 * 1));
                                                                F.l109 = t1865;
                                                            }
                                                            uint8_t t1866 = F.l109;
                                                            if (t1866) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1867 = F.l6;
                                                            void * t1868 = F.l12;
                                                            uint32_t t1869 = GM_LD(uint32_t, (((uint8_t *)t1868) + 4));
                                                            void * t1870 = F.l41;
                                                            void * t1871 = GM_LD(void *, (((uint8_t *)t1870) + 48));
                                                            void * t1872 = F.l41;
                                                            void * t1873 = GM_LD(void *, (((uint8_t *)t1872) + 16));
                                                            void * t1874 = GM_LD(void *, (((uint8_t *)t1873) + 64));
                                                            uint64_t t1875 = F.l42;
                                                            uint64_t t1876 = GM_LD(uint64_t, (((uint8_t *)t1874) + (uintptr_t)t1875 * 8));
                                                            uint64_t t1877 = gm_f_us_cuv01fp(t1876);
                                                            void * t1878 = F.l12;
                                                            uint32_t t1879 = GM_LD(uint32_t, (((uint8_t *)t1878) + 12));
                                                            uint64_t t1880 = (uint64_t)t1879;
                                                            uint64_t r1881; bool o1882 = __builtin_add_overflow(t1877, t1880, &r1881);
                                                            if (o1882) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 505, 52);
                                                            uint64_t t1883 = r1881;
                                                            void * t1884 = (void *)(((uint8_t *)t1871) + (uintptr_t)t1883 * 1);
                                                            void * t1885 = t1884;
                                                            void * t1886 = F.l12;
                                                            uint8_t t1887 = GM_LD(uint8_t, (((uint8_t *)t1886) + 1));
                                                            uint64_t t1888 = gm_f_ldn_94iknnm(t1885, t1887);
                                                            GM_ST(uint64_t, (((uint8_t *)t1867) + (uintptr_t)t1869 * 8), t1888);
                                                            goto gm_lb9;
                                                        }
gm_lb104:;
                                                        {
                                                            uint8_t t1889 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1890 = (uint8_t)(t1889 == ((uint8_t)89ULL));
                                                            if (!t1890) {
                                                                goto gm_lb105;
                                                            }
                                                            void * t1891 = F.l6;
                                                            void * t1892 = F.l5;
                                                            void * t1893 = GM_LD(void *, (((uint8_t *)t1892) + 8));
                                                            uint32_t t1894 = GM_LD(uint32_t, (((uint8_t *)t1893) + 88));
                                                            uint64_t t1895 = GM_LD(uint64_t, (((uint8_t *)t1891) + (uintptr_t)t1894 * 8));
                                                            uint64_t t1896 = gm_f_us_cuv01fp(t1895);
                                                            void * t1897 = GM_INT_TO_PTR(t1896);
                                                            F.l110 = t1897;
                                                            uint8_t t1898 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l110)) != 0);
                                                            if (t1898) {
                                                                void * t1899 = GM_LD(void *, ((uint8_t *)&F.l110));
                                                                F.l43 = t1899;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1900 = F.l12;
                                                            uint32_t t1901 = GM_LD(uint32_t, (((uint8_t *)t1900) + 4));
                                                            uint64_t t1902 = (uint64_t)t1901;
                                                            F.l44 = t1902;
                                                            void * t1903 = F.l43;
                                                            void * t1904 = GM_LD(void *, (((uint8_t *)t1903) + 64));
                                                            uint64_t t1905 = F.l44;
                                                            uint64_t t1906 = GM_LD(uint64_t, (((uint8_t *)t1904) + (uintptr_t)t1905 * 8));
                                                            uint8_t t1907 = (!(t1906 == ((uint64_t)0ULL)));
                                                            if (t1907) {
                                                                F.l111 = ((uint8_t)1);
                                                            } else {
                                                                void * t1908 = F.l43;
                                                                void * t1909 = GM_LD(void *, (((uint8_t *)t1908) + 16));
                                                                void * t1910 = GM_LD(void *, (((uint8_t *)t1909) + 112));
                                                                uint64_t t1911 = F.l44;
                                                                uint8_t t1912 = GM_LD(uint8_t, (((uint8_t *)t1910) + (uintptr_t)t1911 * 1));
                                                                F.l111 = t1912;
                                                            }
                                                            uint8_t t1913 = F.l111;
                                                            if (t1913) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1914 = F.l43;
                                                            void * t1915 = GM_LD(void *, (((uint8_t *)t1914) + 48));
                                                            void * t1916 = F.l43;
                                                            void * t1917 = GM_LD(void *, (((uint8_t *)t1916) + 16));
                                                            void * t1918 = GM_LD(void *, (((uint8_t *)t1917) + 64));
                                                            uint64_t t1919 = F.l44;
                                                            uint64_t t1920 = GM_LD(uint64_t, (((uint8_t *)t1918) + (uintptr_t)t1919 * 8));
                                                            uint64_t t1921 = gm_f_us_cuv01fp(t1920);
                                                            void * t1922 = F.l12;
                                                            uint32_t t1923 = GM_LD(uint32_t, (((uint8_t *)t1922) + 12));
                                                            uint64_t t1924 = (uint64_t)t1923;
                                                            uint64_t r1925; bool o1926 = __builtin_add_overflow(t1921, t1924, &r1925);
                                                            if (o1926) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 511, 40);
                                                            uint64_t t1927 = r1925;
                                                            void * t1928 = (void *)(((uint8_t *)t1915) + (uintptr_t)t1927 * 1);
                                                            void * t1929 = t1928;
                                                            void * t1930 = F.l12;
                                                            uint8_t t1931 = GM_LD(uint8_t, (((uint8_t *)t1930) + 1));
                                                            void * t1932 = F.l6;
                                                            void * t1933 = F.l12;
                                                            uint32_t t1934 = GM_LD(uint32_t, (((uint8_t *)t1933) + 8));
                                                            uint64_t t1935 = GM_LD(uint64_t, (((uint8_t *)t1932) + (uintptr_t)t1934 * 8));
                                                            gm_f_stn_cbrtno6(t1929, t1931, t1935);
                                                            goto gm_lb9;
                                                        }
gm_lb105:;
                                                        {
                                                            uint8_t t1936 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1937 = (uint8_t)(t1936 == ((uint8_t)90ULL));
                                                            if (!t1937) {
                                                                goto gm_lb106;
                                                            }
                                                            void * t1938 = F.l6;
                                                            void * t1939 = F.l12;
                                                            uint32_t t1940 = GM_LD(uint32_t, (((uint8_t *)t1939) + 12));
                                                            uint64_t t1941 = GM_LD(uint64_t, (((uint8_t *)t1938) + (uintptr_t)t1940 * 8));
                                                            F.l45 = t1941;
                                                            uint64_t t1942 = F.l45;
                                                            uint8_t t1943 = ((t1942 == ((uint64_t)0ULL)));
                                                            if (t1943) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1944 = F.l6;
                                                            void * t1945 = F.l12;
                                                            uint32_t t1946 = GM_LD(uint32_t, (((uint8_t *)t1945) + 4));
                                                            uint64_t t1947 = F.l45;
                                                            GM_ST(uint64_t, (((uint8_t *)t1944) + (uintptr_t)t1946 * 8), t1947);
                                                            goto gm_lb9;
                                                        }
gm_lb106:;
                                                        {
                                                            uint8_t t1948 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1949 = (uint8_t)(t1948 == ((uint8_t)91ULL));
                                                            if (!t1949) {
                                                                goto gm_lb107;
                                                            }
                                                            void * t1950 = F.l6;
                                                            void * t1951 = F.l12;
                                                            uint32_t t1952 = GM_LD(uint32_t, (((uint8_t *)t1951) + 12));
                                                            uint32_t t1953 = (uint32_t)(t1952 & ((uint32_t)65535ULL));
                                                            uint64_t t1954 = GM_LD(uint64_t, (((uint8_t *)t1950) + (uintptr_t)t1953 * 8));
                                                            F.l46 = t1954;
                                                            void * t1955 = F.l6;
                                                            void * t1956 = F.l12;
                                                            uint32_t t1957 = GM_LD(uint32_t, (((uint8_t *)t1956) + 12));
                                                            unsigned __int128 n1958 = (unsigned __int128)((uint64_t)16ULL);
                                                            if (n1958 >= 32) gm_trap_shift((uint64_t)n1958, "u32", gm_srcgc0h5so8ul3j, 520, 32);
                                                            uint32_t t1959 = (uint32_t)(t1957 >> (int)n1958);
                                                            uint64_t t1960 = GM_LD(uint64_t, (((uint8_t *)t1955) + (uintptr_t)t1959 * 8));
                                                            F.l47 = t1960;
                                                            void * t1961 = F.l12;
                                                            uint8_t t1962 = GM_LD(uint8_t, (((uint8_t *)t1961) + 1));
                                                            uint8_t t1963 = (uint8_t)(t1962 & ((uint8_t)2ULL));
                                                            uint8_t t1964 = (!(t1963 == ((uint8_t)0ULL)));
                                                            if (t1964) {
                                                                uint64_t t1965 = F.l47;
                                                                uint64_t r1966; bool o1967 = __builtin_add_overflow(t1965, ((uint64_t)1ULL), &r1966);
                                                                uint64_t t1968 = o1967 ? (1 ? ((uint64_t)18446744073709551615ULL) : ((uint64_t)0ULL)) : r1966;
                                                                F.l47 = t1968;
                                                            }
                                                            uint64_t t1969 = F.l46;
                                                            uint64_t t1970 = F.l47;
                                                            uint8_t t1971 = (t1969 > t1970);
                                                            if (t1971) {
                                                                F.l112 = ((uint8_t)1);
                                                            } else {
                                                                void * t1972 = F.l12;
                                                                uint8_t t1973 = GM_LD(uint8_t, (((uint8_t *)t1972) + 1));
                                                                uint8_t t1974 = (uint8_t)(t1973 & ((uint8_t)1ULL));
                                                                uint8_t t1975 = (!(t1974 == ((uint8_t)0ULL)));
                                                                if (t1975) {
                                                                    uint64_t t1976 = F.l47;
                                                                    void * t1977 = F.l6;
                                                                    void * t1978 = F.l12;
                                                                    uint32_t t1979 = GM_LD(uint32_t, (((uint8_t *)t1978) + 8));
                                                                    uint64_t t1980 = (uint64_t)t1979;
                                                                    uint64_t r1981; bool o1982 = __builtin_add_overflow(t1980, ((uint64_t)1ULL), &r1981);
                                                                    if (o1982) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 522, 67);
                                                                    uint64_t t1983 = r1981;
                                                                    uint64_t t1984 = GM_LD(uint64_t, (((uint8_t *)t1977) + (uintptr_t)t1983 * 8));
                                                                    uint8_t t1985 = (t1976 > t1984);
                                                                    F.l113 = t1985;
                                                                } else {
                                                                    F.l113 = ((uint8_t)0);
                                                                }
                                                                uint8_t t1986 = F.l113;
                                                                F.l112 = t1986;
                                                            }
                                                            uint8_t t1987 = F.l112;
                                                            if (t1987) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1988 = F.l0;
                                                            uint64_t t1989 = GM_LD(uint64_t, (((uint8_t *)t1988) + 104));
                                                            if (!((uint64_t)(t1989) <= 255ULL)) gm_trap("integer conversion out of range", gm_srcgc0h5so8ul3j, 523, 27);
                                                            uint8_t t1990 = (uint8_t)t1989;
                                                            F.l48 = t1990;
                                                            void * t1991 = F.l6;
                                                            void * t1992 = F.l12;
                                                            uint32_t t1993 = GM_LD(uint32_t, (((uint8_t *)t1992) + 4));
                                                            uint64_t t1994 = (uint64_t)t1993;
                                                            void * t1995 = gm_f_fat_pnqciib(t1991, t1994);
                                                            uint8_t t1996 = F.l48;
                                                            void * t1997 = F.l6;
                                                            void * t1998 = F.l12;
                                                            uint32_t t1999 = GM_LD(uint32_t, (((uint8_t *)t1998) + 8));
                                                            uint64_t t2000 = GM_LD(uint64_t, (((uint8_t *)t1997) + (uintptr_t)t1999 * 8));
                                                            uint64_t t2001 = F.l46;
                                                            void * t2002 = F.l12;
                                                            uint16_t t2003 = GM_LD(uint16_t, (((uint8_t *)t2002) + 2));
                                                            uint64_t t2004 = (uint64_t)t2003;
                                                            uint64_t r2005; bool o2006 = __builtin_mul_overflow(t2001, t2004, &r2005);
                                                            uint64_t t2007 = r2005;
                                                            uint64_t r2008; bool o2009 = __builtin_add_overflow(t2000, t2007, &r2008);
                                                            uint64_t t2010 = r2008;
                                                            gm_f_stn_cbrtno6(t1995, t1996, t2010);
                                                            void * t2011 = F.l6;
                                                            void * t2012 = F.l12;
                                                            uint32_t t2013 = GM_LD(uint32_t, (((uint8_t *)t2012) + 4));
                                                            uint64_t t2014 = (uint64_t)t2013;
                                                            uint8_t t2015 = F.l48;
                                                            uint64_t t2016 = (uint64_t)t2015;
                                                            uint64_t r2017; bool o2018 = __builtin_add_overflow(t2014, t2016, &r2017);
                                                            if (o2018) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 525, 35);
                                                            uint64_t t2019 = r2017;
                                                            void * t2020 = gm_f_fat_pnqciib(t2011, t2019);
                                                            uint8_t t2021 = F.l48;
                                                            uint64_t t2022 = F.l47;
                                                            uint64_t t2023 = F.l46;
                                                            uint64_t r2024; bool o2025 = __builtin_sub_overflow(t2022, t2023, &r2024);
                                                            if (o2025) gm_trap("integer overflow in `-`", gm_srcgc0h5so8ul3j, 525, 64);
                                                            uint64_t t2026 = r2024;
                                                            gm_f_stn_cbrtno6(t2020, t2021, t2026);
                                                            goto gm_lb9;
                                                        }
gm_lb107:;
                                                        {
                                                            uint8_t t2027 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t2028 = (uint8_t)(t2027 == ((uint8_t)92ULL));
                                                            if (!t2028) {
                                                                goto gm_lb108;
                                                            }
                                                            void * t2029 = F.l6;
                                                            void * t2030 = F.l12;
                                                            uint32_t t2031 = GM_LD(uint32_t, (((uint8_t *)t2030) + 4));
                                                            uint64_t t2032 = GM_LD(uint64_t, (((uint8_t *)t2029) + (uintptr_t)t2031 * 8));
                                                            void * t2033 = F.l12;
                                                            uint32_t t2034 = GM_LD(uint32_t, (((uint8_t *)t2033) + 8));
                                                            uint64_t t2035 = (uint64_t)t2034;
                                                            uint64_t t2036 = (uint64_t)(t2032 & t2035);
                                                            uint8_t t2037 = (!(t2036 == ((uint64_t)0ULL)));
                                                            if (t2037) {
                                                                goto gm_lb6;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb108:;
                                                        {
                                                            uint8_t t2038 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t2039 = (uint8_t)(t2038 == ((uint8_t)93ULL));
                                                            if (!t2039) {
                                                                goto gm_lb109;
                                                            }
                                                            void * t2040 = F.l6;
                                                            void * t2041 = F.l12;
                                                            uint32_t t2042 = GM_LD(uint32_t, (((uint8_t *)t2041) + 4));
                                                            uint64_t t2043 = GM_LD(uint64_t, (((uint8_t *)t2040) + (uintptr_t)t2042 * 8));
                                                            void * t2044 = F.l6;
                                                            void * t2045 = F.l12;
                                                            uint32_t t2046 = GM_LD(uint32_t, (((uint8_t *)t2045) + 8));
                                                            uint64_t t2047 = GM_LD(uint64_t, (((uint8_t *)t2044) + (uintptr_t)t2046 * 8));
                                                            uint8_t t2048 = (t2043 >= t2047);
                                                            if (t2048) {
                                                                goto gm_lb6;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb109:;
                                                        {
                                                            uint8_t t2049 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t2050 = (uint8_t)(t2049 == ((uint8_t)94ULL));
                                                            if (!t2050) {
                                                                goto gm_lb110;
                                                            }
                                                            void * t2051 = F.l6;
                                                            void * t2052 = F.l12;
                                                            uint32_t t2053 = GM_LD(uint32_t, (((uint8_t *)t2052) + 8));
                                                            uint64_t t2054 = GM_LD(uint64_t, (((uint8_t *)t2051) + (uintptr_t)t2053 * 8));
                                                            F.l49 = t2054;
                                                            void * t2055 = F.l12;
                                                            uint8_t t2056 = GM_LD(uint8_t, (((uint8_t *)t2055) + 1));
                                                            uint8_t t2057 = (uint8_t)(t2056 & ((uint8_t)2ULL));
                                                            uint8_t t2058 = (!(t2057 == ((uint8_t)0ULL)));
                                                            if (t2058) {
                                                                uint64_t t2059 = F.l49;
                                                                uint64_t r2060; bool o2061 = __builtin_add_overflow(t2059, ((uint64_t)1ULL), &r2060);
                                                                uint64_t t2062 = o2061 ? (1 ? ((uint64_t)18446744073709551615ULL) : ((uint64_t)0ULL)) : r2060;
                                                                F.l49 = t2062;
                                                            }
                                                            void * t2063 = F.l6;
                                                            void * t2064 = F.l12;
                                                            uint32_t t2065 = GM_LD(uint32_t, (((uint8_t *)t2064) + 4));
                                                            uint64_t t2066 = GM_LD(uint64_t, (((uint8_t *)t2063) + (uintptr_t)t2065 * 8));
                                                            uint64_t t2067 = F.l49;
                                                            uint8_t t2068 = (t2066 > t2067);
                                                            if (t2068) {
                                                                F.l114 = ((uint8_t)1);
                                                            } else {
                                                                void * t2069 = F.l12;
                                                                uint8_t t2070 = GM_LD(uint8_t, (((uint8_t *)t2069) + 1));
                                                                uint8_t t2071 = (uint8_t)(t2070 & ((uint8_t)1ULL));
                                                                uint8_t t2072 = (!(t2071 == ((uint8_t)0ULL)));
                                                                if (t2072) {
                                                                    uint64_t t2073 = F.l49;
                                                                    void * t2074 = F.l6;
                                                                    void * t2075 = F.l12;
                                                                    uint32_t t2076 = GM_LD(uint32_t, (((uint8_t *)t2075) + 12));
                                                                    uint64_t t2077 = GM_LD(uint64_t, (((uint8_t *)t2074) + (uintptr_t)t2076 * 8));
                                                                    uint8_t t2078 = (t2073 > t2077);
                                                                    F.l115 = t2078;
                                                                } else {
                                                                    F.l115 = ((uint8_t)0);
                                                                }
                                                                uint8_t t2079 = F.l115;
                                                                F.l114 = t2079;
                                                            }
                                                            uint8_t t2080 = F.l114;
                                                            if (t2080) {
                                                                goto gm_lb6;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb110:;
                                                        {
                                                            uint8_t t2081 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t2082 = (uint8_t)(t2081 == ((uint8_t)95ULL));
                                                            if (!t2082) {
                                                                goto gm_lb111;
                                                            }
                                                            void * t2083 = F.l0;
                                                            void * t2084 = F.l6;
                                                            void * t2085 = F.l12;
                                                            uint32_t t2086 = GM_LD(uint32_t, (((uint8_t *)t2085) + 8));
                                                            uint64_t t2087 = GM_LD(uint64_t, (((uint8_t *)t2084) + (uintptr_t)t2086 * 8));
                                                            void * t2088 = F.l12;
                                                            uint32_t t2089 = GM_LD(uint32_t, (((uint8_t *)t2088) + 12));
                                                            uint64_t t2090 = (uint64_t)t2089;
                                                            uint64_t r2091; bool o2092 = __builtin_add_overflow(t2087, t2090, &r2091);
                                                            uint64_t t2093 = r2091;
                                                            void * t2094 = F.l12;
                                                            uint16_t t2095 = GM_LD(uint16_t, (((uint8_t *)t2094) + 2));
                                                            uint64_t t2096 = (uint64_t)t2095;
                                                            void * t2097 = F.l12;
                                                            uint8_t t2098 = GM_LD(uint8_t, (((uint8_t *)t2097) + 1));
                                                            uint64_t t2099 = (uint64_t)t2098;
                                                            unsigned __int128 n2100 = (unsigned __int128)t2099;
                                                            if (n2100 >= 64) gm_trap_shift((uint64_t)n2100, "u64", gm_srcgc0h5so8ul3j, 535, 69);
                                                            uint64_t r2101 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n2100);
                                                            bool o2102 = (uint64_t)(r2101 >> (int)n2100) != ((uint64_t)1ULL);
                                                            if (o2102) gm_trap("integer overflow in `<<`", gm_srcgc0h5so8ul3j, 535, 69);
                                                            uint64_t t2103 = r2101;
                                                            void * t2104 = gm_f_vm_view_fo2var1(t2083, t2093, t2096, t2103, ((uint8_t)0));
                                                            F.l116 = t2104;
                                                            uint8_t t2105 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l116)) != 0);
                                                            if (t2105) {
                                                                void * t2106 = GM_LD(void *, ((uint8_t *)&F.l116));
                                                                F.l50 = t2106;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t2107 = F.l6;
                                                            void * t2108 = F.l12;
                                                            uint32_t t2109 = GM_LD(uint32_t, (((uint8_t *)t2108) + 4));
                                                            uint64_t t2110 = (uint64_t)t2109;
                                                            void * t2111 = gm_f_fat_pnqciib(t2107, t2110);
                                                            void * t2112 = F.l12;
                                                            uint16_t t2113 = GM_LD(uint16_t, (((uint8_t *)t2112) + 2));
                                                            uint64_t t2114 = ((uintptr_t)t2113) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2115;
                                                            GM_ST(void *, (uint8_t *)&t2115, (void *)(((uint8_t *)t2111 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2115 + 8, (uintptr_t)(t2114));
                                                            void * t2116 = F.l50;
                                                            void * t2117 = F.l12;
                                                            uint16_t t2118 = GM_LD(uint16_t, (((uint8_t *)t2117) + 2));
                                                            uint64_t t2119 = ((uintptr_t)t2118) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2120;
                                                            GM_ST(void *, (uint8_t *)&t2120, (void *)(((uint8_t *)t2116 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2120 + 8, (uintptr_t)(t2119));
                                                            gm_b16_8 t2121 = GM_LD(gm_b16_8, ((uint8_t *)&t2120));
                                                            gm_f_copy_from_f7j6p05(t2115, t2121);
                                                            goto gm_lb9;
                                                        }
gm_lb111:;
                                                        {
                                                            uint8_t t2122 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t2123 = (uint8_t)(t2122 == ((uint8_t)96ULL));
                                                            if (!t2123) {
                                                                goto gm_lb112;
                                                            }
                                                            void * t2124 = F.l0;
                                                            void * t2125 = F.l6;
                                                            void * t2126 = F.l12;
                                                            uint32_t t2127 = GM_LD(uint32_t, (((uint8_t *)t2126) + 4));
                                                            uint64_t t2128 = GM_LD(uint64_t, (((uint8_t *)t2125) + (uintptr_t)t2127 * 8));
                                                            void * t2129 = F.l12;
                                                            uint32_t t2130 = GM_LD(uint32_t, (((uint8_t *)t2129) + 12));
                                                            uint64_t t2131 = (uint64_t)t2130;
                                                            uint64_t r2132; bool o2133 = __builtin_add_overflow(t2128, t2131, &r2132);
                                                            uint64_t t2134 = r2132;
                                                            void * t2135 = F.l12;
                                                            uint16_t t2136 = GM_LD(uint16_t, (((uint8_t *)t2135) + 2));
                                                            uint64_t t2137 = (uint64_t)t2136;
                                                            void * t2138 = F.l12;
                                                            uint8_t t2139 = GM_LD(uint8_t, (((uint8_t *)t2138) + 1));
                                                            uint64_t t2140 = (uint64_t)t2139;
                                                            unsigned __int128 n2141 = (unsigned __int128)t2140;
                                                            if (n2141 >= 64) gm_trap_shift((uint64_t)n2141, "u64", gm_srcgc0h5so8ul3j, 539, 69);
                                                            uint64_t r2142 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n2141);
                                                            bool o2143 = (uint64_t)(r2142 >> (int)n2141) != ((uint64_t)1ULL);
                                                            if (o2143) gm_trap("integer overflow in `<<`", gm_srcgc0h5so8ul3j, 539, 69);
                                                            uint64_t t2144 = r2142;
                                                            void * t2145 = gm_f_vm_view_fo2var1(t2124, t2134, t2137, t2144, ((uint8_t)1));
                                                            F.l117 = t2145;
                                                            uint8_t t2146 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l117)) != 0);
                                                            if (t2146) {
                                                                void * t2147 = GM_LD(void *, ((uint8_t *)&F.l117));
                                                                F.l51 = t2147;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t2148 = F.l51;
                                                            void * t2149 = F.l12;
                                                            uint16_t t2150 = GM_LD(uint16_t, (((uint8_t *)t2149) + 2));
                                                            uint64_t t2151 = ((uintptr_t)t2150) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2152;
                                                            GM_ST(void *, (uint8_t *)&t2152, (void *)(((uint8_t *)t2148 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2152 + 8, (uintptr_t)(t2151));
                                                            void * t2153 = F.l6;
                                                            void * t2154 = F.l12;
                                                            uint32_t t2155 = GM_LD(uint32_t, (((uint8_t *)t2154) + 8));
                                                            uint64_t t2156 = (uint64_t)t2155;
                                                            void * t2157 = gm_f_fat_pnqciib(t2153, t2156);
                                                            void * t2158 = F.l12;
                                                            uint16_t t2159 = GM_LD(uint16_t, (((uint8_t *)t2158) + 2));
                                                            uint64_t t2160 = ((uintptr_t)t2159) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2161;
                                                            GM_ST(void *, (uint8_t *)&t2161, (void *)(((uint8_t *)t2157 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2161 + 8, (uintptr_t)(t2160));
                                                            gm_b16_8 t2162 = GM_LD(gm_b16_8, ((uint8_t *)&t2161));
                                                            gm_f_copy_from_f7j6p05(t2152, t2162);
                                                            goto gm_lb9;
                                                        }
gm_lb112:;
                                                    }
                                                    {
                                                        {
                                                            uint8_t t2163 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t2164 = (uint8_t)(t2163 == ((uint8_t)97ULL));
                                                            if (!t2164) {
                                                                goto gm_lb113;
                                                            }
                                                            void * t2165 = F.l12;
                                                            uint32_t t2166 = GM_LD(uint32_t, (((uint8_t *)t2165) + 12));
                                                            uint64_t t2167 = (uint64_t)t2166;
                                                            F.l52 = t2167;
                                                            void * t2168 = F.l6;
                                                            void * t2169 = F.l12;
                                                            uint32_t t2170 = GM_LD(uint32_t, (((uint8_t *)t2169) + 4));
                                                            uint64_t t2171 = (uint64_t)t2170;
                                                            void * t2172 = gm_f_fat_pnqciib(t2168, t2171);
                                                            uint64_t t2173 = F.l52;
                                                            uint64_t t2174 = ((uintptr_t)t2173) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2175;
                                                            GM_ST(void *, (uint8_t *)&t2175, (void *)(((uint8_t *)t2172 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2175 + 8, (uintptr_t)(t2174));
                                                            void * t2176 = F.l6;
                                                            void * t2177 = F.l12;
                                                            uint32_t t2178 = GM_LD(uint32_t, (((uint8_t *)t2177) + 8));
                                                            uint64_t t2179 = (uint64_t)t2178;
                                                            void * t2180 = gm_f_fat_pnqciib(t2176, t2179);
                                                            uint64_t t2181 = F.l52;
                                                            uint64_t t2182 = ((uintptr_t)t2181) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2183;
                                                            GM_ST(void *, (uint8_t *)&t2183, (void *)(((uint8_t *)t2180 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2183 + 8, (uintptr_t)(t2182));
                                                            gm_b16_8 t2184 = GM_LD(gm_b16_8, ((uint8_t *)&t2183));
                                                            gm_f_copy_from_f7j6p05(t2175, t2184);
                                                            goto gm_lb9;
                                                        }
gm_lb113:;
                                                        {
                                                            uint8_t t2185 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t2186 = (uint8_t)(t2185 == ((uint8_t)98ULL));
                                                            if (!t2186) {
                                                                goto gm_lb114;
                                                            }
                                                            void * t2187 = F.l6;
                                                            void * t2188 = F.l12;
                                                            uint32_t t2189 = GM_LD(uint32_t, (((uint8_t *)t2188) + 4));
                                                            uint64_t t2190 = (uint64_t)t2189;
                                                            void * t2191 = gm_f_fat_pnqciib(t2187, t2190);
                                                            void * t2192 = F.l12;
                                                            uint32_t t2193 = GM_LD(uint32_t, (((uint8_t *)t2192) + 8));
                                                            uint64_t t2194 = ((uintptr_t)t2193) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2195;
                                                            GM_ST(void *, (uint8_t *)&t2195, (void *)(((uint8_t *)t2191 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2195 + 8, (uintptr_t)(t2194));
                                                            gm_f_fill_abmf5g5(t2195, ((uint8_t)0ULL));
                                                            goto gm_lb9;
                                                        }
gm_lb114:;
                                                        {
                                                            uint8_t t2196 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t2197 = (uint8_t)(t2196 == ((uint8_t)99ULL));
                                                            if (!t2197) {
                                                                goto gm_lb115;
                                                            }
                                                            void * t2198 = F.l0;
                                                            void * t2199 = F.l5;
                                                            void * t2200 = F.l7;
                                                            void * t2201 = F.l9;
                                                            uint64_t t2202 = gm_f_bc_pc_vubo137(t2200, t2201);
                                                            void * t2203 = F.l12;
                                                            uint32_t t2204 = GM_LD(uint32_t, (((uint8_t *)t2203) + 4));
                                                            void * t2205 = gm_f_vm_push_2g99aig((void *)NULL, cx, NULL, t2198, t2199, t2202, t2204);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            F.l119 = t2205;
                                                            uint8_t t2206 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l119)) != 0);
                                                            if (t2206) {
                                                                void * t2207 = GM_LD(void *, ((uint8_t *)&F.l119));
                                                                F.l118 = t2207;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t2208 = F.l118;
                                                            F.l5 = t2208;
                                                            void * t2209 = F.l5;
                                                            void * t2210 = GM_LD(void *, (((uint8_t *)t2209) + 16));
                                                            F.l6 = t2210;
                                                            void * t2211 = F.l5;
                                                            void * t2212 = GM_LD(void *, (((uint8_t *)t2211) + 8));
                                                            void * t2213 = GM_LD(void *, (((uint8_t *)t2212) + 16));
                                                            F.l7 = t2213;
                                                            void * t2214 = F.l7;
                                                            F.l9 = t2214;
                                                            goto gm_lb8;
                                                        }
gm_lb115:;
                                                        {
                                                            uint8_t t2215 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t2216 = (uint8_t)(t2215 == ((uint8_t)100ULL));
                                                            if (!t2216) {
                                                                goto gm_lb116;
                                                            }
                                                            void * t2217 = F.l6;
                                                            void * t2218 = F.l12;
                                                            uint32_t t2219 = GM_LD(uint32_t, (((uint8_t *)t2218) + 4));
                                                            uint64_t t2220 = GM_LD(uint64_t, (((uint8_t *)t2217) + (uintptr_t)t2219 * 8));
                                                            F.l53 = t2220;
                                                            void * t2221 = F.l5;
                                                            uint8_t t2222 = (uint8_t)(GM_LD(void *, ((uint8_t *)t2221)) != 0);
                                                            if (t2222) {
                                                                void * t2223 = GM_LD(void *, ((uint8_t *)t2221));
                                                                F.l54 = t2223;
                                                            } else {
                                                                void * t2224 = F.l5;
                                                                void * t2225 = GM_LD(void *, (((uint8_t *)t2224) + 8));
                                                                uint64_t t2226 = GM_LD(uint64_t, ((((uint8_t *)t2225) + 48) + 8));
                                                                uint8_t t2227 = (!(t2226 == ((uint64_t)0ULL)));
                                                                if (t2227) {
                                                                    void * t2228 = F.l0;
                                                                    void * t2229 = F.l5;
                                                                    void * t2230 = GM_LD(void *, (((uint8_t *)t2229) + 8));
                                                                    void * t2231 = F.l6;
                                                                    gm_b0_1 t2232 = gm_f_vm_drop_locals_63aeq2c((void *)NULL, cx, NULL, t2228, t2230, t2231);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                void * t2233 = F.l0;
                                                                void * t2234 = F.l5;
                                                                gm_b16_8 t2235 = GM_LD(gm_b16_8, (((uint8_t *)t2234) + 24));
                                                                uint64_t t2236 = F.l53;
                                                                gm_f_wr_word_npte9fs(t2233, t2235, t2236);
                                                                F.l11 = ((uint8_t)1);
                                                                goto gm_lb6;
                                                            }
                                                            {
                                                                {
                                                                    void * t2237 = F.l5;
                                                                    {
                                                                        {
                                                                            uint8_t t2238 = (uint8_t)(GM_LD(void *, (((uint8_t *)t2237) + 40)) != 0);
                                                                            if (t2238) {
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
                                                                    uint8_t t2239 = F.l120;
                                                                    if (!t2239) {
                                                                        goto gm_lb118;
                                                                    }
                                                                    void * t2240 = F.l5;
                                                                    uint32_t t2241 = GM_LD(uint32_t, (((uint8_t *)t2240) + 68));
                                                                    uint8_t t2242 = (!(t2241 == ((uint32_t)4294967295ULL)));
                                                                    if (!t2242) {
                                                                        goto gm_lb118;
                                                                    }
                                                                    void * t2243 = F.l5;
                                                                    void * t2244 = GM_LD(void *, (((uint8_t *)t2243) + 8));
                                                                    uint64_t t2245 = GM_LD(uint64_t, ((((uint8_t *)t2244) + 48) + 8));
                                                                    uint8_t t2246 = ((t2245 == ((uint64_t)0ULL)));
                                                                    if (!t2246) {
                                                                        goto gm_lb118;
                                                                    }
                                                                    void * t2247 = F.l54;
                                                                    void * t2248 = GM_LD(void *, (((uint8_t *)t2247) + 16));
                                                                    void * t2249 = F.l5;
                                                                    uint32_t t2250 = GM_LD(uint32_t, (((uint8_t *)t2249) + 68));
                                                                    uint64_t t2251 = F.l53;
                                                                    GM_ST(uint64_t, (((uint8_t *)t2248) + (uintptr_t)t2250 * 8), t2251);
                                                                    void * t2252 = F.l0;
                                                                    void * t2253 = F.l5;
                                                                    gm_f_vm_pop_3snfhib(t2252, t2253);
                                                                    void * t2254 = F.l54;
                                                                    void * t2255 = F.l54;
                                                                    uint64_t t2256 = GM_LD(uint64_t, (((uint8_t *)t2255) + 56));
                                                                    uint64_t r2257; bool o2258 = __builtin_add_overflow(t2256, ((uint64_t)1ULL), &r2257);
                                                                    uint64_t t2259 = r2257;
                                                                    GM_ST(uint64_t, (((uint8_t *)t2254) + 56), t2259);
                                                                    void * t2260 = F.l54;
                                                                    F.l5 = t2260;
                                                                    goto gm_lb117;
                                                                }
gm_lb118:;
                                                                void * t2261 = F.l0;
                                                                void * t2262 = F.l5;
                                                                uint64_t t2263 = F.l53;
                                                                gm_f_vm_ret_ng182f0((void *)&F.l121, (void *)NULL, cx, NULL, t2261, t2262, ((uint8_t)1), t2263);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                uint8_t t2264 = (uint8_t)!((((uint8_t *)&F.l121))[0] != 0);
                                                                if (t2264) {
                                                                } else {
                                                                    gm_t76123gfet73g t2265 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&F.l121) + 8));
                                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2265);
                                                                    goto gm_fdone;
                                                                }
                                                                void * t2266 = GM_LD(void *, (((uint8_t *)&F.l121) + 8));
                                                                F.l5 = t2266;
                                                            }
gm_lb117:;
                                                            void * t2267 = F.l5;
                                                            void * t2268 = GM_LD(void *, (((uint8_t *)t2267) + 16));
                                                            F.l6 = t2268;
                                                            void * t2269 = F.l5;
                                                            void * t2270 = GM_LD(void *, (((uint8_t *)t2269) + 8));
                                                            void * t2271 = GM_LD(void *, (((uint8_t *)t2270) + 16));
                                                            F.l7 = t2271;
                                                            void * t2272 = F.l7;
                                                            void * t2273 = F.l5;
                                                            uint64_t t2274 = GM_LD(uint64_t, (((uint8_t *)t2273) + 56));
                                                            void * t2275 = gm_f_bc_at_91tc4br(t2272, t2274);
                                                            F.l9 = t2275;
                                                            goto gm_lb8;
                                                        }
gm_lb116:;
                                                        {
                                                            {
                                                                {
                                                                    uint8_t t2276 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t2277 = (uint8_t)(t2276 == ((uint8_t)101ULL));
                                                                    if (!t2277) {
                                                                        goto gm_lb124;
                                                                    }
                                                                    goto gm_lb123;
                                                                }
gm_lb124:;
                                                                {
                                                                    uint8_t t2278 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t2279 = (uint8_t)(t2278 == ((uint8_t)102ULL));
                                                                    if (!t2279) {
                                                                        goto gm_lb125;
                                                                    }
                                                                    goto gm_lb123;
                                                                }
gm_lb125:;
                                                                goto gm_lb122;
                                                            }
gm_lb123:;
                                                            void * t2280 = F.l12;
                                                            gm_t9qkh0rsooc8d t2281 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t2280));
                                                            uint8_t t2282 = GM_LD(uint8_t, (((uint8_t *)&t2281) + 0));
                                                            uint8_t t2283 = (uint8_t)((t2282 == ((uint8_t)102ULL)));
                                                            gm_t9qkh0rsooc8d t2284;
                                                            GM_ST(uint8_t, ((uint8_t *)&t2284 + 0), ((uint8_t)102ULL));
                                                            if (t2283) {
                                                                void * t2285 = F.l5;
                                                                gm_b16_8 t2286 = GM_LD(gm_b16_8, (((uint8_t *)t2285) + 24));
                                                                void * t2287 = F.l6;
                                                                void * t2288 = F.l12;
                                                                uint32_t t2289 = GM_LD(uint32_t, (((uint8_t *)t2288) + 4));
                                                                uint64_t t2290 = (uint64_t)t2289;
                                                                void * t2291 = gm_f_fat_pnqciib(t2287, t2290);
                                                                void * t2292 = F.l12;
                                                                uint32_t t2293 = GM_LD(uint32_t, (((uint8_t *)t2292) + 8));
                                                                uint64_t t2294 = ((uintptr_t)t2293) - (uintptr_t)((uint64_t)0ULL);
                                                                gm_b16_8 t2295;
                                                                GM_ST(void *, (uint8_t *)&t2295, (void *)(((uint8_t *)t2291 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                                GM_ST(uintptr_t, (uint8_t *)&t2295 + 8, (uintptr_t)(t2294));
                                                                gm_b16_8 t2296 = GM_LD(gm_b16_8, ((uint8_t *)&t2295));
                                                                gm_f_copy_from_f7j6p05(t2286, t2296);
                                                            }
                                                            void * t2297 = F.l5;
                                                            {
                                                                {
                                                                    uint8_t t2298 = (uint8_t)(GM_LD(void *, ((uint8_t *)t2297)) != 0);
                                                                    if (t2298) {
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
                                                            uint8_t t2299 = F.l122;
                                                            if (t2299) {
                                                                void * t2300 = F.l5;
                                                                void * t2301 = GM_LD(void *, (((uint8_t *)t2300) + 8));
                                                                uint64_t t2302 = GM_LD(uint64_t, ((((uint8_t *)t2301) + 48) + 8));
                                                                uint8_t t2303 = (!(t2302 == ((uint64_t)0ULL)));
                                                                if (t2303) {
                                                                    void * t2304 = F.l0;
                                                                    void * t2305 = F.l5;
                                                                    void * t2306 = GM_LD(void *, (((uint8_t *)t2305) + 8));
                                                                    void * t2307 = F.l6;
                                                                    gm_b0_1 t2308 = gm_f_vm_drop_locals_63aeq2c((void *)NULL, cx, NULL, t2304, t2306, t2307);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                F.l11 = ((uint8_t)1);
                                                                goto gm_lb6;
                                                            }
                                                            void * t2309 = F.l0;
                                                            void * t2310 = F.l5;
                                                            gm_f_vm_ret_ng182f0((void *)&F.l123, (void *)NULL, cx, NULL, t2309, t2310, ((uint8_t)0), ((uint64_t)0ULL));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            uint8_t t2311 = (uint8_t)!((((uint8_t *)&F.l123))[0] != 0);
                                                            if (t2311) {
                                                            } else {
                                                                gm_t76123gfet73g t2312 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&F.l123) + 8));
                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2312);
                                                                goto gm_fdone;
                                                            }
                                                            void * t2313 = GM_LD(void *, (((uint8_t *)&F.l123) + 8));
                                                            F.l5 = t2313;
                                                            void * t2314 = F.l5;
                                                            void * t2315 = GM_LD(void *, (((uint8_t *)t2314) + 16));
                                                            F.l6 = t2315;
                                                            void * t2316 = F.l5;
                                                            void * t2317 = GM_LD(void *, (((uint8_t *)t2316) + 8));
                                                            void * t2318 = GM_LD(void *, (((uint8_t *)t2317) + 16));
                                                            F.l7 = t2318;
                                                            void * t2319 = F.l7;
                                                            void * t2320 = F.l5;
                                                            uint64_t t2321 = GM_LD(uint64_t, (((uint8_t *)t2320) + 56));
                                                            void * t2322 = gm_f_bc_at_91tc4br(t2319, t2321);
                                                            F.l9 = t2322;
                                                            goto gm_lb8;
                                                        }
gm_lb122:;
                                                        {
                                                            {
                                                                {
                                                                    uint8_t t2323 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t2324 = (uint8_t)(t2323 == ((uint8_t)0ULL));
                                                                    if (!t2324) {
                                                                        goto gm_lb131;
                                                                    }
                                                                    goto gm_lb130;
                                                                }
gm_lb131:;
                                                                {
                                                                    uint8_t t2325 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t2326 = (uint8_t)(t2325 == ((uint8_t)1ULL));
                                                                    if (!t2326) {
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
                                                void * t2327 = F.l9;
                                                void * t2328 = gm_f_bc_at_91tc4br(t2327, ((uint64_t)1ULL));
                                                F.l9 = t2328;
                                            }
                                        }
gm_lb8:;
                                    }
                                }
                            }
gm_lb6:;
                        }
                        switch (gm_c_vm_run_j1mlbuk_2329(&F, env, cx, inst, gm_out)) {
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
        void * t2410 = F.l2;
        uint8_t t2411 = GM_LD(uint8_t, (((uint8_t *)t2410) + 160));
        if (t2411) {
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
                void * t2412 = GM_LD(void *, ((uint8_t *)&F.l1));
                uint64_t t2413 = GM_LD(uint64_t, ((((uint8_t *)t2412) + 136) + 8));
                uint8_t t2414 = ((t2413 == ((uint64_t)0ULL)));
                if (!t2414) {
                    goto gm_lb137;
                }
                uint32_t t2415 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 48));
                uint32_t t2416 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 8));
                uint8_t t2417 = ((t2415 == t2416));
                if (!t2417) {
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
        void * t2418 = F.l0;
        void * t2419 = GM_LD(void *, ((uint8_t *)&F.l1));
        uint32_t t2420 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 48));
        gm_tbl8il92l97ut t2421;
        GM_ST(uint32_t, (uint8_t *)&t2421 + 12, 0);
        GM_ST(void *, ((uint8_t *)&t2421 + 0), t2419);
        GM_ST(uint32_t, ((uint8_t *)&t2421 + 8), t2420);
        uint32_t t2422 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 8));
        gm_b16_8 t2423 = F.l3;
        gm_f_vm_return_qeo1dqj((void *)&(*(gm_tcfa6l7reoosn *)gm_out), (void *)NULL, cx, NULL, t2418, t2421, t2422, t2423);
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
