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
typedef struct gm_csc7lc6jlkqkuq { uint64_t f0; uint64_t f1; } gm_csc7lc6jlkqkuq;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { uint8_t a[8]; } gm_t2doi72kmmlil;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
_Static_assert(sizeof(gm_csc7lc6jlkqkuq) == 16 && _Alignof(gm_csc7lc6jlkqkuq) == 8 && offsetof(gm_csc7lc6jlkqkuq, f0) == 0 && offsetof(gm_csc7lc6jlkqkuq, f1) == 8, "layout of `Mark`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
_Static_assert(sizeof(gm_t2doi72kmmlil) == 8 && _Alignof(gm_t2doi72kmmlil) == 1 && offsetof(gm_t2doi72kmmlil, a) == 0, "layout of `[8]u8`");
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tn68el8d14vku v0; gm_tn68el8d14vku v1; gm_tf5srh4mp4b3i v2; uint8_t v3; void * v4; uint32_t v5; } f1; } gm_t76123gfet73g;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; } f1; } gm_t8588ma2cr9d7;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(i: usize, x: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_b16_8 a[1]; } gm_tpmdr2hmdhsqr;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; uint8_t v1; } f1; } gm_t1ec8br9ddkav;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t76123gfet73g) == 24 && _Alignof(gm_t76123gfet73g) == 8 && offsetof(gm_t76123gfet73g, f0) == 0 && offsetof(gm_t76123gfet73g, f1) == 8, "layout of `Flow`");
_Static_assert(sizeof(gm_t8588ma2cr9d7) == 12 && _Alignof(gm_t8588ma2cr9d7) == 4 && offsetof(gm_t8588ma2cr9d7, f0) == 0 && offsetof(gm_t8588ma2cr9d7, f1) == 4, "layout of `Builtin`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; } f1; } gm_tcfa6l7reoosn;
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tpmdr2hmdhsqr) == 16 && _Alignof(gm_tpmdr2hmdhsqr) == 8 && offsetof(gm_tpmdr2hmdhsqr, a) == 0, "layout of `[1]string`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_t1ec8br9ddkav) == 32 && _Alignof(gm_t1ec8br9ddkav) == 8 && offsetof(gm_t1ec8br9ddkav, f0) == 0 && offsetof(gm_t1ec8br9ddkav, f1) == 8, "layout of `Flow!bool`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; uint32_t v17; gm_tnpifv20irnph v18; uint32_t v19; } f1; } gm_t53at80pfdus3;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tcfa6l7reoosn) == 32 && _Alignof(gm_tcfa6l7reoosn) == 8 && offsetof(gm_tcfa6l7reoosn, f0) == 0 && offsetof(gm_tcfa6l7reoosn, f1) == 8, "layout of `Flow!()`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_t53at80pfdus3) == 56 && _Alignof(gm_t53at80pfdus3) == 8 && offsetof(gm_t53at80pfdus3, f0) == 0 && offsetof(gm_t53at80pfdus3, f1) == 8, "layout of `TyKind`");
struct gm_fr_copy_from_f7j6p05 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_tq06jtm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_2p7d2kv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_fill_abmf5g5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_46el73v {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_get_u64_tgpb2vh {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_kind_htv6093 {
    gm_frame h;
    gm_t53at80pfdus3 ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_t53at80pfdus3 ret;
};
struct gm_fr_list_fufbgf7 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mark_kpppm1j {
    gm_frame h;
    gm_t2lqu8jsj511d ret;
};
struct gm_fr_opt_inner_q4ga84u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_push_rluch9r {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_rd_word_8flcq6o {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_regrow_bslikk9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_release_jn5kqdi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_tmp_8k6u9c9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_truncate_j7f0pmi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_unsupported_70vvk1e {
    gm_frame h;
    gm_t76123gfet73g ret;
};
struct gm_fr_us_cuv01fp {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_vector_builtin_3fn933h {
    gm_frame h;
    gm_trqfvmjtt4sij l23; /* args */
    gm_trqfvmjtt4sij l56; /* args */
    gm_tcfa6l7reoosn ret;
};
__attribute__((aligned(4))) void gm_f_apply_builtin_41dffti(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t8588ma2cr9d7 a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6, gm_b16_8 a7);
__attribute__((aligned(4))) void gm_f_binop_nrsq3mp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_ts6oqppjh0ba3 a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6, gm_b16_8 a7, gm_b16_8 a8);
__attribute__((aligned(4))) void gm_f_cmp_op_mflafbf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_ts6oqppjh0ba3 a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_b16_8 a5);
__attribute__((aligned(4))) void gm_f_convert_is6an2k(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t8588ma2cr9d7 a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_copy_from_f7j6p05(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_deinit_tq06jtm(void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_2p7d2kv(void);
__attribute__((aligned(4))) void gm_f_equal_e5vf82h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_fill_abmf5g5(gm_b16_8 a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_46el73v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_get_u64_tgpb2vh(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) unsigned __int128 gm_f_get_uint_bq8c4b7(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_t8588ma2cr9d7 gm_f_lane_scalar_hgnqjfe(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) void gm_f_list_fufbgf7(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_make_some_tvb9ubk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_csc7lc6jlkqkuq gm_f_mark_kpppm1j(void * a0);
inline __attribute__((aligned(4))) gm_csguankko4lmhd gm_f_opt_inner_q4ga84u(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rluch9r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_put_uint_cddin99(void * a0, gm_b16_8 a1, unsigned __int128 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_rd_word_8flcq6o(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_bslikk9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_release_jn5kqdi(void * a0, gm_csc7lc6jlkqkuq a1);
__attribute__((aligned(4))) uint64_t gm_f_size_hr4b76n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b16_8 gm_f_tmp_8k6u9c9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((noinline)) gm_b16_8 gm_f_tmp_next_dalgo1f(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_trap_qh84l9d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_truncate_j7f0pmi(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_unsupported_70vvk1e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0);
__attribute__((aligned(4))) void gm_f_vector_builtin_3fn933h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t8588ma2cr9d7 a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6, gm_b16_8 a7);
extern const uint8_t gm_s1tv0n9hk7497[58];
extern const uint8_t gm_s4lpfn3di4rp9[66];
extern const uint8_t gm_s5e5797b1jurs[20];
extern const uint8_t gm_scqqkvgm1j3cs[65];
extern const uint8_t gm_slnkfiltk5b43[57];
extern const uint8_t gm_sm94b3smoinpd[60];
extern const uint8_t gm_smsrao7h22muv[61];
extern const uint8_t gm_so6lu2e8ofi9v[69];
extern const uint8_t gm_spnr4ftjbm9m9[61];
extern const uint8_t gm_spqlqjii789ln[57];
extern const uint8_t gm_sqofr58g480ri[39];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src2ah81i3aa8hm[];
extern const char gm_srcc24pnihhgkug[];
extern const char gm_srcnqtpfma6qe4a[];
extern const char gm_srcns60k96jj1mt[];
extern const char gm_srcpit8mdn0781q[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_ssvci9220kuoj[45];
extern const gm_tmpl gm_tplav8bdvvt8rem;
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
inline __attribute__((aligned(4))) void gm_f_deinit_tq06jtm(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_tq06jtm F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 153u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 16));
    uint8_t t4 = (t3 > ((uint64_t)0ULL));
    if (t4) {
        void * t5 = gm_l0;
        void * t6 = GM_LD(void *, ((((uint8_t *)t5) + 24) + 8));
        void * t7 = GM_LD(void *, (((uint8_t *)t6) + 16));
        void * t8 = gm_l0;
        void * t9 = GM_LD(void *, (((uint8_t *)t8) + 24));
        void * t10 = gm_l0;
        void * t11 = GM_LD(void *, ((uint8_t *)t10));
        void * t12 = t11;
        void * t13 = gm_l0;
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 16));
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)16ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))GM_PTR_UNTAG(t18))(t9, t12, t17, ((uint64_t)8ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_2p7d2kv();
    GM_ST(gm_b16_8, ((uint8_t *)t20), t21);
    void * t22 = gm_l0;
    GM_ST(uint64_t, (((uint8_t *)t22) + 16), ((uint64_t)0ULL));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_2p7d2kv(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_2p7d2kv F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 696, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_46el73v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_46el73v F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slnkfiltk5b43));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(56));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplav8bdvvt8rem), t3);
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
inline __attribute__((aligned(4))) uint64_t gm_f_get_u64_tgpb2vh(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_u64_tgpb2vh F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l2;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t3 = (t2 <= ((uint64_t)8ULL));
    if (t3) {
        void * t4 = gm_l0;
        gm_b16_8 t5 = gm_l1;
        uint64_t t6 = gm_f_rd_word_8flcq6o(t4, t5);
        gm_l2 = t6;
    } else {
        void * t7 = gm_l0;
        gm_b16_8 t8 = gm_l1;
        unsigned __int128 t9 = gm_f_get_uint_bq8c4b7(t7, t8);
        uint64_t t10 = (uint64_t)t9;
        gm_l2 = t10;
    }
    uint64_t t11 = gm_l2;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_htv6093 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&(*(gm_t53at80pfdus3 *)gm_out), t4, GM_CONV(gm_csguankko4lmhd, t5));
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
inline __attribute__((aligned(4))) void gm_f_list_fufbgf7(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fufbgf7 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_2p7d2kv();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_csc7lc6jlkqkuq gm_f_mark_kpppm1j(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mark_kpppm1j F;
    void * gm_l0; /* m */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((((uint8_t *)t2) + 360) + 40));
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 360) + 48));
    gm_t2lqu8jsj511d t6;
    GM_ST(uint64_t, ((uint8_t *)&t6 + 0), t3);
    GM_ST(uint64_t, ((uint8_t *)&t6 + 8), t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_csc7lc6jlkqkuq, F.ret);
gm_fprop:
    return GM_CONV(gm_csc7lc6jlkqkuq, F.ret);
}
inline __attribute__((aligned(4))) gm_csguankko4lmhd gm_f_opt_inner_q4ga84u(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_opt_inner_q4ga84u F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* inner */
    GM_STACK_CHECK_SHALLOW(&F, 106u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_t53at80pfdus3 gm_l3;
    {
        {
            void * t4 = gm_l0;
            gm_t88rcucg1b7uk t5 = gm_l1;
            gm_f_kind_htv6093((void *)&gm_l3, t4, GM_CONV(gm_csguankko4lmhd, t5));
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)13ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t8 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l3) + 8));
            gm_l2 = t8;
            gm_t88rcucg1b7uk t9 = gm_l2;
            F.ret = t9;
            goto gm_fret;
        }
gm_lb2:;
        gm_t88rcucg1b7uk t10 = gm_l1;
        F.ret = t10;
        goto gm_fret;
        F.ret = GM_ZERO(gm_t88rcucg1b7uk);
        goto gm_fret;
    }
gm_lb1:;
gm_fret:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
gm_fprop:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rluch9r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_rluch9r F;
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
        gm_b16_8 t9 = gm_f_empty_slice_2p7d2kv();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_bslikk9((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_rd_word_8flcq6o(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_rd_word_8flcq6o F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 89));
    if (t3) {
        uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t5 = ((t4 == ((uint64_t)8ULL)));
        if (t5) {
            void * t6 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t7, gm_srcnqtpfma6qe4a, 329, 36);
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)t6) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t9 = (uint64_t)t8;
            void * t10 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t11, gm_srcnqtpfma6qe4a, 329, 49);
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)t10) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t13 = (uint64_t)t12;
            unsigned __int128 n14 = (unsigned __int128)((uint64_t)8ULL);
            if (n14 >= 64) gm_trap_shift((uint64_t)n14, "u64", gm_srcnqtpfma6qe4a, 329, 45);
            uint64_t r15 = (uint64_t)((uint64_t)t13 << (int)n14);
            bool o16 = (uint64_t)(r15 >> (int)n14) != t13;
            if (o16) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 329, 45);
            uint64_t t17 = r15;
            uint64_t t18 = (uint64_t)(t9 | t17);
            void * t19 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t20, gm_srcnqtpfma6qe4a, 329, 68);
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t19) + (uintptr_t)((uint64_t)2ULL) * 1));
            uint64_t t22 = (uint64_t)t21;
            unsigned __int128 n23 = (unsigned __int128)((uint64_t)16ULL);
            if (n23 >= 64) gm_trap_shift((uint64_t)n23, "u64", gm_srcnqtpfma6qe4a, 329, 64);
            uint64_t r24 = (uint64_t)((uint64_t)t22 << (int)n23);
            bool o25 = (uint64_t)(r24 >> (int)n23) != t22;
            if (o25) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 329, 64);
            uint64_t t26 = r24;
            uint64_t t27 = (uint64_t)(t18 | t26);
            void * t28 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t29, gm_srcnqtpfma6qe4a, 329, 88);
            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t28) + (uintptr_t)((uint64_t)3ULL) * 1));
            uint64_t t31 = (uint64_t)t30;
            unsigned __int128 n32 = (unsigned __int128)((uint64_t)24ULL);
            if (n32 >= 64) gm_trap_shift((uint64_t)n32, "u64", gm_srcnqtpfma6qe4a, 329, 84);
            uint64_t r33 = (uint64_t)((uint64_t)t31 << (int)n32);
            bool o34 = (uint64_t)(r33 >> (int)n32) != t31;
            if (o34) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 329, 84);
            uint64_t t35 = r33;
            uint64_t t36 = (uint64_t)(t27 | t35);
            void * t37 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)4ULL) >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)((uint64_t)4ULL), t38, gm_srcnqtpfma6qe4a, 329, 108);
            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)t37) + (uintptr_t)((uint64_t)4ULL) * 1));
            uint64_t t40 = (uint64_t)t39;
            unsigned __int128 n41 = (unsigned __int128)((uint64_t)32ULL);
            if (n41 >= 64) gm_trap_shift((uint64_t)n41, "u64", gm_srcnqtpfma6qe4a, 329, 104);
            uint64_t r42 = (uint64_t)((uint64_t)t40 << (int)n41);
            bool o43 = (uint64_t)(r42 >> (int)n41) != t40;
            if (o43) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 329, 104);
            uint64_t t44 = r42;
            uint64_t t45 = (uint64_t)(t36 | t44);
            void * t46 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)5ULL) >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)((uint64_t)5ULL), t47, gm_srcnqtpfma6qe4a, 329, 128);
            uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)t46) + (uintptr_t)((uint64_t)5ULL) * 1));
            uint64_t t49 = (uint64_t)t48;
            unsigned __int128 n50 = (unsigned __int128)((uint64_t)40ULL);
            if (n50 >= 64) gm_trap_shift((uint64_t)n50, "u64", gm_srcnqtpfma6qe4a, 329, 124);
            uint64_t r51 = (uint64_t)((uint64_t)t49 << (int)n50);
            bool o52 = (uint64_t)(r51 >> (int)n50) != t49;
            if (o52) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 329, 124);
            uint64_t t53 = r51;
            uint64_t t54 = (uint64_t)(t45 | t53);
            void * t55 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)6ULL) >= (uintptr_t)(t56)) gm_trap_index((uintptr_t)((uint64_t)6ULL), t56, gm_srcnqtpfma6qe4a, 329, 148);
            uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)t55) + (uintptr_t)((uint64_t)6ULL) * 1));
            uint64_t t58 = (uint64_t)t57;
            unsigned __int128 n59 = (unsigned __int128)((uint64_t)48ULL);
            if (n59 >= 64) gm_trap_shift((uint64_t)n59, "u64", gm_srcnqtpfma6qe4a, 329, 144);
            uint64_t r60 = (uint64_t)((uint64_t)t58 << (int)n59);
            bool o61 = (uint64_t)(r60 >> (int)n59) != t58;
            if (o61) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 329, 144);
            uint64_t t62 = r60;
            uint64_t t63 = (uint64_t)(t54 | t62);
            void * t64 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)7ULL) >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)((uint64_t)7ULL), t65, gm_srcnqtpfma6qe4a, 329, 168);
            uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)t64) + (uintptr_t)((uint64_t)7ULL) * 1));
            uint64_t t67 = (uint64_t)t66;
            unsigned __int128 n68 = (unsigned __int128)((uint64_t)56ULL);
            if (n68 >= 64) gm_trap_shift((uint64_t)n68, "u64", gm_srcnqtpfma6qe4a, 329, 164);
            uint64_t r69 = (uint64_t)((uint64_t)t67 << (int)n68);
            bool o70 = (uint64_t)(r69 >> (int)n68) != t67;
            if (o70) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 329, 164);
            uint64_t t71 = r69;
            uint64_t t72 = (uint64_t)(t63 | t71);
            F.ret = t72;
            goto gm_fret;
        }
        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t74 = ((t73 == ((uint64_t)4ULL)));
        if (t74) {
            void * t75 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t76)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t76, gm_srcnqtpfma6qe4a, 330, 36);
            uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)t75) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t78 = (uint64_t)t77;
            void * t79 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t80, gm_srcnqtpfma6qe4a, 330, 49);
            uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)t79) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t82 = (uint64_t)t81;
            unsigned __int128 n83 = (unsigned __int128)((uint64_t)8ULL);
            if (n83 >= 64) gm_trap_shift((uint64_t)n83, "u64", gm_srcnqtpfma6qe4a, 330, 45);
            uint64_t r84 = (uint64_t)((uint64_t)t82 << (int)n83);
            bool o85 = (uint64_t)(r84 >> (int)n83) != t82;
            if (o85) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 330, 45);
            uint64_t t86 = r84;
            uint64_t t87 = (uint64_t)(t78 | t86);
            void * t88 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t89)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t89, gm_srcnqtpfma6qe4a, 330, 68);
            uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)t88) + (uintptr_t)((uint64_t)2ULL) * 1));
            uint64_t t91 = (uint64_t)t90;
            unsigned __int128 n92 = (unsigned __int128)((uint64_t)16ULL);
            if (n92 >= 64) gm_trap_shift((uint64_t)n92, "u64", gm_srcnqtpfma6qe4a, 330, 64);
            uint64_t r93 = (uint64_t)((uint64_t)t91 << (int)n92);
            bool o94 = (uint64_t)(r93 >> (int)n92) != t91;
            if (o94) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 330, 64);
            uint64_t t95 = r93;
            uint64_t t96 = (uint64_t)(t87 | t95);
            void * t97 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t98)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t98, gm_srcnqtpfma6qe4a, 330, 88);
            uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)t97) + (uintptr_t)((uint64_t)3ULL) * 1));
            uint64_t t100 = (uint64_t)t99;
            unsigned __int128 n101 = (unsigned __int128)((uint64_t)24ULL);
            if (n101 >= 64) gm_trap_shift((uint64_t)n101, "u64", gm_srcnqtpfma6qe4a, 330, 84);
            uint64_t r102 = (uint64_t)((uint64_t)t100 << (int)n101);
            bool o103 = (uint64_t)(r102 >> (int)n101) != t100;
            if (o103) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 330, 84);
            uint64_t t104 = r102;
            uint64_t t105 = (uint64_t)(t96 | t104);
            F.ret = t105;
            goto gm_fret;
        }
        uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t107 = ((t106 == ((uint64_t)1ULL)));
        if (t107) {
            void * t108 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t109, gm_srcnqtpfma6qe4a, 331, 36);
            uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)t108) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t111 = (uint64_t)t110;
            F.ret = t111;
            goto gm_fret;
        }
        uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t113 = ((t112 == ((uint64_t)2ULL)));
        if (t113) {
            void * t114 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t115)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t115, gm_srcnqtpfma6qe4a, 332, 36);
            uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)t114) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t117 = (uint64_t)t116;
            void * t118 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t119)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t119, gm_srcnqtpfma6qe4a, 332, 49);
            uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)t118) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t121 = (uint64_t)t120;
            unsigned __int128 n122 = (unsigned __int128)((uint64_t)8ULL);
            if (n122 >= 64) gm_trap_shift((uint64_t)n122, "u64", gm_srcnqtpfma6qe4a, 332, 45);
            uint64_t r123 = (uint64_t)((uint64_t)t121 << (int)n122);
            bool o124 = (uint64_t)(r123 >> (int)n122) != t121;
            if (o124) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 332, 45);
            uint64_t t125 = r123;
            uint64_t t126 = (uint64_t)(t117 | t125);
            F.ret = t126;
            goto gm_fret;
        }
    }
    void * t127 = gm_l0;
    gm_b16_8 t128 = gm_l1;
    unsigned __int128 t129 = gm_f_get_uint_bq8c4b7(t127, t128);
    uint64_t t130 = (uint64_t)t129;
    F.ret = t130;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_bslikk9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_bslikk9 F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_release_jn5kqdi(void * a0, gm_csc7lc6jlkqkuq a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_release_jn5kqdi F;
    void * gm_l0; /* m */
    gm_t2lqu8jsj511d gm_l1; /* mk */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t2lqu8jsj511d, a1);
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
    GM_ST(uint64_t, ((((uint8_t *)t2) + 360) + 40), t3);
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    GM_ST(uint64_t, ((((uint8_t *)t4) + 360) + 48), t5);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b16_8 gm_f_tmp_8k6u9c9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_tmp_8k6u9c9 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* n */
    void * gm_l2; /* sc */
    gm_b16_8 gm_l3; /* chunk */
    uint64_t gm_l4; /* base */
    uint64_t gm_l5; /* top */
    uint64_t gm_l6; /* size */
    gm_b16_8 gm_l7; /* b */
    GM_STACK_CHECK(&F, 524u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 360);
    gm_l2 = t3;
    void * t4 = gm_l2;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t4) + 8));
    void * t7 = gm_l2;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 40));
    if ((uintptr_t)t8 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t8, t6, gm_srcpit8mdn0781q, 394, 14);
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)t5) + (uintptr_t)t8 * 16));
    gm_l3 = t9;
    void * t10 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t11 = (uintptr_t)t10;
    gm_l4 = t11;
    uint64_t t12 = gm_l4;
    void * t13 = gm_l2;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 48));
    uint64_t r15; bool o16 = __builtin_add_overflow(t12, t14, &r15);
    if (o16) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 398, 14);
    uint64_t t17 = r15;
    uint64_t r18; bool o19 = __builtin_add_overflow(t17, ((uint64_t)7ULL), &r18);
    if (o19) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 398, 14);
    uint64_t t20 = r18;
    uint64_t t21 = gm_f_us_cuv01fp(((uint64_t)7ULL));
    uint64_t t22 = (uint64_t)~t21;
    uint64_t t23 = (uint64_t)(t20 & t22);
    uint64_t t24 = gm_l4;
    uint64_t r25; bool o26 = __builtin_sub_overflow(t23, t24, &r25);
    if (o26) gm_trap("integer overflow in `-`", gm_srcpit8mdn0781q, 398, 12);
    uint64_t t27 = r25;
    gm_l5 = t27;
    uint64_t t28 = gm_l1;
    uint64_t t29 = gm_f_us_cuv01fp(t28);
    gm_l6 = t29;
    uint64_t t30 = gm_l1;
    uint8_t t31 = ((t30 == ((uint64_t)0ULL)));
    if (t31) {
        gm_l8 = ((uint8_t)1);
    } else {
        uint64_t t32 = gm_l5;
        uint64_t t33 = gm_l6;
        uint64_t r34; bool o35 = __builtin_add_overflow(t32, t33, &r34);
        if (o35) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 400, 18);
        uint64_t t36 = r34;
        uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t38 = (t36 > t37);
        gm_l8 = t38;
    }
    uint8_t t39 = gm_l8;
    if (t39) {
        void * t40 = gm_l0;
        uint64_t t41 = gm_l1;
        gm_b16_8 t42 = gm_f_tmp_next_dalgo1f((void *)NULL, cx, NULL, t40, t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t42;
        goto gm_fret;
    }
    void * t43 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t45 = gm_l5;
    uint64_t t46 = gm_l5;
    uint64_t t47 = gm_l6;
    uint64_t r48; bool o49 = __builtin_add_overflow(t46, t47, &r48);
    if (o49) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 401, 21);
    uint64_t t50 = r48;
    uint64_t t51 = (uintptr_t)t45;
    uint64_t t52 = (uintptr_t)t50;
    if (t51 > t52 || t52 > (uintptr_t)t44) gm_trap_slice(t51, t52, t44, gm_srcpit8mdn0781q, 401, 10);
    uint64_t t53 = ((uintptr_t)t50) - (uintptr_t)t45;
    gm_b16_8 t54;
    GM_ST(void *, (uint8_t *)&t54, (void *)(((uint8_t *)t43 + (uintptr_t)t45 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(t53));
    gm_l7 = t54;
    void * t55 = gm_l2;
    uint64_t t56 = gm_l5;
    uint64_t t57 = gm_l6;
    uint64_t r58; bool o59 = __builtin_add_overflow(t56, t57, &r58);
    if (o59) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 402, 14);
    uint64_t t60 = r58;
    GM_ST(uint64_t, (((uint8_t *)t55) + 48), t60);
    gm_b16_8 t61 = gm_l7;
    gm_f_fill_abmf5g5(t61, ((uint8_t)0ULL));
    gm_b16_8 t62 = gm_l7;
    F.ret = t62;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_truncate_j7f0pmi(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_j7f0pmi F;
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
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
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
inline __attribute__((aligned(4))) void gm_f_unsupported_70vvk1e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_unsupported_70vvk1e F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_tnpifv20irnph t5;
    GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t4);
    gm_b16_8 t6 = gm_f_format_46el73v((void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    gm_f_trap_qh84l9d((void *)&(*(gm_t76123gfet73g *)gm_out), (void *)NULL, cx, NULL, t2, t3, t7);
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
__attribute__((aligned(4))) void gm_f_vector_builtin_3fn933h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t8588ma2cr9d7 a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6, gm_b16_8 a7) {
    struct gm_fr_vector_builtin_3fn933h F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t8588ma2cr9d7 gm_l2; /* op */
    gm_t88rcucg1b7uk gm_l3; /* res_ty */
    gm_t88rcucg1b7uk gm_l4; /* t0 */
    gm_t88rcucg1b7uk gm_l5; /* t1 */
    gm_b16_8 gm_l6; /* v */
    gm_b16_8 gm_l7; /* dst */
    uint64_t gm_l8; /* n */
    gm_t88rcucg1b7uk gm_l9; /* lane */
    uint64_t gm_l10; /* sz */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* i */
    gm_b16_8 gm_l14; /* x */
    gm_b16_8 gm_l15; /* y */
    uint8_t gm_l16; /* r */
    uint64_t gm_l17; /* n */
    gm_t88rcucg1b7uk gm_l18; /* lane */
    uint64_t gm_l19; /* sz */
    gm_t2lqu8jsj511d gm_l20; /* mk */
    gm_b16_8 gm_l21; /* acc */
    gm_b16_8 gm_l22; /* next */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* i */
    gm_b16_8 gm_l27; /* x */
    gm_t8588ma2cr9d7 gm_l28; /* scalar */
    uint8_t gm_l29; /* r */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    uint8_t gm_l32; /* x */
    uint8_t gm_l33; /* r */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    uint8_t gm_l36; /* x */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    uint64_t gm_l39; /* i */
    uint8_t gm_l40; /* x */
    gm_t2doi72kmmlil gm_l41; /* b */
    uint64_t gm_l42; /* c */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    uint8_t gm_l45; /* x */
    uint64_t gm_l46; /* n */
    gm_t88rcucg1b7uk gm_l47; /* lane */
    uint64_t gm_l48; /* sz */
    uint64_t gm_l49; /* <tmp> */
    uint64_t gm_l50; /* <tmp> */
    uint64_t gm_l51; /* i */
    uint64_t gm_l52; /* n */
    gm_t88rcucg1b7uk gm_l53; /* lane */
    uint64_t gm_l54; /* sz */
    gm_t8588ma2cr9d7 gm_l55; /* scalar */
    uint64_t gm_l57; /* <tmp> */
    uint64_t gm_l58; /* <tmp> */
    uint64_t gm_l59; /* i */
    gm_b16_8 gm_l60; /* <tmp> */
    uint64_t gm_l61; /* <tmp> */
    gm_b16_8 gm_l62; /* x */
    uint64_t gm_l63; /* n */
    gm_t88rcucg1b7uk gm_l64; /* from */
    gm_t88rcucg1b7uk gm_l65; /* to */
    uint64_t gm_l66; /* fsz */
    uint64_t gm_l67; /* tsz */
    gm_t8588ma2cr9d7 gm_l68; /* how */
    uint64_t gm_l69; /* <tmp> */
    uint64_t gm_l70; /* <tmp> */
    uint64_t gm_l71; /* i */
    gm_t9qkh0rsooc8d gm_l72; /* lop */
    uint64_t gm_l73; /* n */
    gm_t88rcucg1b7uk gm_l74; /* from */
    gm_t88rcucg1b7uk gm_l75; /* to */
    uint64_t gm_l76; /* fsz */
    uint64_t gm_l77; /* tsz */
    gm_t8588ma2cr9d7 gm_l78; /* scalar */
    uint64_t gm_l79; /* <tmp> */
    uint64_t gm_l80; /* <tmp> */
    uint64_t gm_l81; /* i */
    gm_b16_8 gm_l82; /* x */
    gm_b16_8 gm_l83; /* d */
    gm_tpmdr2hmdhsqr gm_l84; /* args */
    uint8_t gm_l85; /* nv */
    uint64_t gm_l86; /* n */
    gm_t88rcucg1b7uk gm_l87; /* lane */
    uint64_t gm_l88; /* sz */
    uint64_t gm_l89; /* ops */
    uint64_t gm_l90; /* <tmp> */
    uint64_t gm_l91; /* <tmp> */
    uint64_t gm_l92; /* j */
    uint64_t gm_l93; /* k */
    gm_b16_8 gm_l94; /* src */
    uint64_t gm_l95; /* r */
    uint64_t gm_l96; /* <tmp> */
    uint64_t gm_l97; /* <tmp> */
    uint64_t gm_l98; /* i */
    uint64_t gm_l99; /* k */
    GM_STACK_CHECK(&F, 8552u);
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
    gm_t53at80pfdus3 gm_l100;
    gm_t1ec8br9ddkav gm_l101;
    gm_t1ec8br9ddkav gm_l102;
    gm_t1ec8br9ddkav gm_l103;
    gm_t1ec8br9ddkav gm_l104;
    gm_t1ec8br9ddkav gm_l105;
    gm_t1ec8br9ddkav gm_l106;
    uint8_t gm_l107;
    gm_t53at80pfdus3 gm_l108;
    gm_tcfa6l7reoosn gm_l109;
    gm_tcfa6l7reoosn gm_l110;
    uint8_t gm_l111;
    uint8_t gm_l112;
    gm_tf5srh4mp4b3i gm_l113;
    gm_t53at80pfdus3 gm_l114;
    gm_t53at80pfdus3 gm_l115;
    gm_tcfa6l7reoosn gm_l116;
    gm_t53at80pfdus3 gm_l117;
    gm_t53at80pfdus3 gm_l118;
    uint8_t gm_l119;
    gm_t53at80pfdus3 gm_l120;
    gm_tcfa6l7reoosn gm_l121;
    gm_t53at80pfdus3 gm_l122;
    gm_t53at80pfdus3 gm_l123;
    gm_tcfa6l7reoosn gm_l124;
    gm_tcfa6l7reoosn gm_l125;
    gm_t53at80pfdus3 gm_l126;
    uint8_t gm_l127;
    {
        {
            {
                {
                    {
                        uint8_t t130 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                        uint8_t t131 = (uint8_t)(t130 == ((uint8_t)41ULL));
                        if (!t131) {
                            goto gm_lb4;
                        }
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        uint8_t t132 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                        uint8_t t133 = (uint8_t)(t132 == ((uint8_t)42ULL));
                        if (!t133) {
                            goto gm_lb5;
                        }
                        goto gm_lb3;
                    }
gm_lb5:;
                    {
                        uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                        uint8_t t135 = (uint8_t)(t134 == ((uint8_t)43ULL));
                        if (!t135) {
                            goto gm_lb6;
                        }
                        goto gm_lb3;
                    }
gm_lb6:;
                    {
                        uint8_t t136 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                        uint8_t t137 = (uint8_t)(t136 == ((uint8_t)44ULL));
                        if (!t137) {
                            goto gm_lb7;
                        }
                        goto gm_lb3;
                    }
gm_lb7:;
                    {
                        uint8_t t138 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                        uint8_t t139 = (uint8_t)(t138 == ((uint8_t)45ULL));
                        if (!t139) {
                            goto gm_lb8;
                        }
                        goto gm_lb3;
                    }
gm_lb8:;
                    {
                        uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                        uint8_t t141 = (uint8_t)(t140 == ((uint8_t)46ULL));
                        if (!t141) {
                            goto gm_lb9;
                        }
                        goto gm_lb3;
                    }
gm_lb9:;
                    goto gm_lb2;
                }
gm_lb3:;
                {
                    {
                        {
                            void * t142 = gm_l0;
                            gm_t88rcucg1b7uk t143 = gm_l4;
                            gm_f_kind_htv6093((void *)&gm_l100, t142, GM_CONV(gm_csguankko4lmhd, t143));
                        }
                        uint8_t t144 = GM_LD(uint8_t, (((uint8_t *)&gm_l100) + 0));
                        uint8_t t145 = (uint8_t)(t144 == ((uint8_t)11ULL));
                        if (!t145) {
                            goto gm_lb11;
                        }
                        uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l100) + 8));
                        gm_l8 = t146;
                        gm_t88rcucg1b7uk t147 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l100) + 8) + 8));
                        gm_l9 = t147;
                        void * t148 = gm_l0;
                        gm_t88rcucg1b7uk t149 = gm_l9;
                        uint64_t t150 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t148, t149);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t151 = gm_f_us_cuv01fp(t150);
                        gm_l10 = t151;
                        gm_l12 = ((uint64_t)0ULL);
                        uint64_t t152 = gm_l8;
                        uint64_t t153 = gm_f_us_cuv01fp(t152);
                        gm_l11 = t153;
                        {
                            for (;;) {
                                uint64_t t154 = gm_l12;
                                uint64_t t155 = gm_l11;
                                uint8_t t156 = (t154 < t155);
                                if (!t156) {
                                    goto gm_lb12;
                                }
                                {
                                    {
                                        {
                                            uint64_t t157 = gm_l12;
                                            gm_l13 = t157;
                                            void * t158 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                            uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t159)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t159, gm_srcns60k96jj1mt, 12, 22);
                                            void * t160 = GM_LD(void *, (((uint8_t *)t158) + (uintptr_t)((uint64_t)0ULL) * 16));
                                            uint64_t t161 = GM_LD(uint64_t, ((((uint8_t *)t158) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                            uint64_t t162 = gm_l13;
                                            uint64_t t163 = gm_l10;
                                            uint64_t r164; bool o165 = __builtin_mul_overflow(t162, t163, &r164);
                                            if (o165) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 12, 27);
                                            uint64_t t166 = r164;
                                            uint64_t t167 = gm_l13;
                                            uint64_t r168; bool o169 = __builtin_add_overflow(t167, ((uint64_t)1ULL), &r168);
                                            if (o169) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 12, 36);
                                            uint64_t t170 = r168;
                                            uint64_t t171 = gm_l10;
                                            uint64_t r172; bool o173 = __builtin_mul_overflow(t170, t171, &r172);
                                            if (o173) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 12, 35);
                                            uint64_t t174 = r172;
                                            uint64_t t175 = (uintptr_t)t166;
                                            uint64_t t176 = (uintptr_t)t174;
                                            if (t175 > t176 || t176 > (uintptr_t)t161) gm_trap_slice(t175, t176, t161, gm_srcns60k96jj1mt, 12, 22);
                                            uint64_t t177 = ((uintptr_t)t174) - (uintptr_t)t166;
                                            gm_b16_8 t178;
                                            GM_ST(void *, (uint8_t *)&t178, (void *)(((uint8_t *)t160 + (uintptr_t)t166 * 1)));
                                            GM_ST(uintptr_t, (uint8_t *)&t178 + 8, (uintptr_t)(t177));
                                            gm_l14 = t178;
                                            void * t179 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                            uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t180)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t180, gm_srcns60k96jj1mt, 13, 22);
                                            void * t181 = GM_LD(void *, (((uint8_t *)t179) + (uintptr_t)((uint64_t)1ULL) * 16));
                                            uint64_t t182 = GM_LD(uint64_t, ((((uint8_t *)t179) + (uintptr_t)((uint64_t)1ULL) * 16) + 8));
                                            uint64_t t183 = gm_l13;
                                            uint64_t t184 = gm_l10;
                                            uint64_t r185; bool o186 = __builtin_mul_overflow(t183, t184, &r185);
                                            if (o186) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 13, 27);
                                            uint64_t t187 = r185;
                                            uint64_t t188 = gm_l13;
                                            uint64_t r189; bool o190 = __builtin_add_overflow(t188, ((uint64_t)1ULL), &r189);
                                            if (o190) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 13, 36);
                                            uint64_t t191 = r189;
                                            uint64_t t192 = gm_l10;
                                            uint64_t r193; bool o194 = __builtin_mul_overflow(t191, t192, &r193);
                                            if (o194) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 13, 35);
                                            uint64_t t195 = r193;
                                            uint64_t t196 = (uintptr_t)t187;
                                            uint64_t t197 = (uintptr_t)t195;
                                            if (t196 > t197 || t197 > (uintptr_t)t182) gm_trap_slice(t196, t197, t182, gm_srcns60k96jj1mt, 13, 22);
                                            uint64_t t198 = ((uintptr_t)t195) - (uintptr_t)t187;
                                            gm_b16_8 t199;
                                            GM_ST(void *, (uint8_t *)&t199, (void *)(((uint8_t *)t181 + (uintptr_t)t187 * 1)));
                                            GM_ST(uintptr_t, (uint8_t *)&t199 + 8, (uintptr_t)(t198));
                                            gm_l15 = t199;
                                            {
                                                {
                                                    uint8_t t200 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                    uint8_t t201 = (uint8_t)(t200 == ((uint8_t)41ULL));
                                                    if (!t201) {
                                                        goto gm_lb18;
                                                    }
                                                    void * t202 = gm_l0;
                                                    gm_tl874t2atnlh3 t203 = gm_l1;
                                                    gm_t88rcucg1b7uk t204 = gm_l9;
                                                    gm_b16_8 t205 = gm_l14;
                                                    gm_b16_8 t206 = gm_l15;
                                                    gm_f_equal_e5vf82h((void *)&gm_l101, (void *)NULL, cx, NULL, t202, t203, t204, t205, t206);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint8_t t207 = (uint8_t)!((((uint8_t *)&gm_l101))[0] != 0);
                                                    if (t207) {
                                                    } else {
                                                        gm_t76123gfet73g t208 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l101) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t208);
                                                        goto gm_fdone;
                                                    }
                                                    uint8_t t209 = GM_LD(uint8_t, (((uint8_t *)&gm_l101) + 8));
                                                    gm_l16 = t209;
                                                    goto gm_lb17;
                                                }
gm_lb18:;
                                                {
                                                    uint8_t t210 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                    uint8_t t211 = (uint8_t)(t210 == ((uint8_t)42ULL));
                                                    if (!t211) {
                                                        goto gm_lb19;
                                                    }
                                                    void * t212 = gm_l0;
                                                    gm_tl874t2atnlh3 t213 = gm_l1;
                                                    gm_t88rcucg1b7uk t214 = gm_l9;
                                                    gm_b16_8 t215 = gm_l14;
                                                    gm_b16_8 t216 = gm_l15;
                                                    gm_f_equal_e5vf82h((void *)&gm_l102, (void *)NULL, cx, NULL, t212, t213, t214, t215, t216);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint8_t t217 = (uint8_t)!((((uint8_t *)&gm_l102))[0] != 0);
                                                    if (t217) {
                                                    } else {
                                                        gm_t76123gfet73g t218 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l102) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t218);
                                                        goto gm_fdone;
                                                    }
                                                    uint8_t t219 = GM_LD(uint8_t, (((uint8_t *)&gm_l102) + 8));
                                                    uint8_t t220 = (uint8_t)!t219;
                                                    gm_l16 = t220;
                                                    goto gm_lb17;
                                                }
gm_lb19:;
                                                {
                                                    uint8_t t221 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                    uint8_t t222 = (uint8_t)(t221 == ((uint8_t)43ULL));
                                                    if (!t222) {
                                                        goto gm_lb20;
                                                    }
                                                    void * t223 = gm_l0;
                                                    gm_tl874t2atnlh3 t224 = gm_l1;
                                                    gm_t88rcucg1b7uk t225 = gm_l9;
                                                    gm_b16_8 t226 = gm_l14;
                                                    gm_b16_8 t227 = gm_l15;
                                                    gm_ts6oqppjh0ba3 t228;
                                                    GM_ST(uint8_t, (uint8_t *)&t228 + 1, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t228 + 0), ((uint8_t)10ULL));
                                                    gm_f_cmp_op_mflafbf((void *)&gm_l103, (void *)NULL, cx, NULL, t223, t224, t228, t225, t226, t227);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint8_t t229 = (uint8_t)!((((uint8_t *)&gm_l103))[0] != 0);
                                                    if (t229) {
                                                    } else {
                                                        gm_t76123gfet73g t230 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l103) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t230);
                                                        goto gm_fdone;
                                                    }
                                                    uint8_t t231 = GM_LD(uint8_t, (((uint8_t *)&gm_l103) + 8));
                                                    gm_l16 = t231;
                                                    goto gm_lb17;
                                                }
gm_lb20:;
                                                {
                                                    uint8_t t232 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                    uint8_t t233 = (uint8_t)(t232 == ((uint8_t)44ULL));
                                                    if (!t233) {
                                                        goto gm_lb21;
                                                    }
                                                    void * t234 = gm_l0;
                                                    gm_tl874t2atnlh3 t235 = gm_l1;
                                                    gm_t88rcucg1b7uk t236 = gm_l9;
                                                    gm_b16_8 t237 = gm_l14;
                                                    gm_b16_8 t238 = gm_l15;
                                                    gm_ts6oqppjh0ba3 t239;
                                                    GM_ST(uint8_t, (uint8_t *)&t239 + 1, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t239 + 0), ((uint8_t)11ULL));
                                                    gm_f_cmp_op_mflafbf((void *)&gm_l104, (void *)NULL, cx, NULL, t234, t235, t239, t236, t237, t238);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint8_t t240 = (uint8_t)!((((uint8_t *)&gm_l104))[0] != 0);
                                                    if (t240) {
                                                    } else {
                                                        gm_t76123gfet73g t241 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l104) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t241);
                                                        goto gm_fdone;
                                                    }
                                                    uint8_t t242 = GM_LD(uint8_t, (((uint8_t *)&gm_l104) + 8));
                                                    gm_l16 = t242;
                                                    goto gm_lb17;
                                                }
gm_lb21:;
                                                {
                                                    uint8_t t243 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                    uint8_t t244 = (uint8_t)(t243 == ((uint8_t)45ULL));
                                                    if (!t244) {
                                                        goto gm_lb22;
                                                    }
                                                    void * t245 = gm_l0;
                                                    gm_tl874t2atnlh3 t246 = gm_l1;
                                                    gm_t88rcucg1b7uk t247 = gm_l9;
                                                    gm_b16_8 t248 = gm_l14;
                                                    gm_b16_8 t249 = gm_l15;
                                                    gm_ts6oqppjh0ba3 t250;
                                                    GM_ST(uint8_t, (uint8_t *)&t250 + 1, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t250 + 0), ((uint8_t)12ULL));
                                                    gm_f_cmp_op_mflafbf((void *)&gm_l105, (void *)NULL, cx, NULL, t245, t246, t250, t247, t248, t249);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint8_t t251 = (uint8_t)!((((uint8_t *)&gm_l105))[0] != 0);
                                                    if (t251) {
                                                    } else {
                                                        gm_t76123gfet73g t252 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l105) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t252);
                                                        goto gm_fdone;
                                                    }
                                                    uint8_t t253 = GM_LD(uint8_t, (((uint8_t *)&gm_l105) + 8));
                                                    gm_l16 = t253;
                                                    goto gm_lb17;
                                                }
gm_lb22:;
                                                {
                                                    void * t254 = gm_l0;
                                                    gm_tl874t2atnlh3 t255 = gm_l1;
                                                    gm_t88rcucg1b7uk t256 = gm_l9;
                                                    gm_b16_8 t257 = gm_l14;
                                                    gm_b16_8 t258 = gm_l15;
                                                    gm_ts6oqppjh0ba3 t259;
                                                    GM_ST(uint8_t, (uint8_t *)&t259 + 1, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t259 + 0), ((uint8_t)13ULL));
                                                    gm_f_cmp_op_mflafbf((void *)&gm_l106, (void *)NULL, cx, NULL, t254, t255, t259, t256, t257, t258);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint8_t t260 = (uint8_t)!((((uint8_t *)&gm_l106))[0] != 0);
                                                    if (t260) {
                                                    } else {
                                                        gm_t76123gfet73g t261 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l106) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t261);
                                                        goto gm_fdone;
                                                    }
                                                    uint8_t t262 = GM_LD(uint8_t, (((uint8_t *)&gm_l106) + 8));
                                                    gm_l16 = t262;
                                                    goto gm_lb17;
                                                }
gm_lb23:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 14, 22);
                                            }
gm_lb17:;
                                            void * t263 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                            uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                            uint64_t t265 = gm_l13;
                                            if ((uintptr_t)t265 >= (uintptr_t)(t264)) gm_trap_index((uintptr_t)t265, t264, gm_srcns60k96jj1mt, 22, 17);
                                            uint8_t t266 = gm_l16;
                                            if (t266) {
                                                gm_l107 = ((uint8_t)1ULL);
                                            } else {
                                                gm_l107 = ((uint8_t)0ULL);
                                            }
                                            uint8_t t267 = gm_l107;
                                            GM_ST(uint8_t, (((uint8_t *)t263) + (uintptr_t)t265 * 1), t267);
                                            goto gm_lb15;
                                        }
gm_lb16:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 11, 13);
                                    }
gm_lb15:;
                                }
gm_lb14:;
                                uint64_t t268 = gm_l12;
                                uint64_t r269; bool o270 = __builtin_add_overflow(t268, ((uint64_t)1ULL), &r269);
                                uint64_t t271 = r269;
                                gm_l12 = t271;
                            }
                        }
gm_lb12:;
                        {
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
                    }
gm_lb11:;
                    {
                        void * t272 = gm_l0;
                        gm_tl874t2atnlh3 t273 = gm_l1;
                        gm_b16_8 t274;
                        GM_ST(void *, (uint8_t *)&t274, (void *)(gm_s4lpfn3di4rp9));
                        GM_ST(uintptr_t, (uint8_t *)&t274 + 8, (uintptr_t)(65));
                        gm_t76123gfet73g t275;
                        gm_f_trap_qh84l9d((void *)&t275, (void *)NULL, cx, NULL, t272, t273, t274);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t275);
                        goto gm_fdone;
                    }
                    gm_tcfa6l7reoosn t276 = GM_ZERO(gm_tcfa6l7reoosn);
                    memmove(gm_out, ((uint8_t *)&t276), 32);
                    goto gm_fdone;
                }
gm_lb10:;
            }
gm_lb2:;
        }
        {
            {
                {
                    {
                        uint8_t t278 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                        uint8_t t279 = (uint8_t)(t278 == ((uint8_t)47ULL));
                        if (!t279) {
                            goto gm_lb26;
                        }
                        goto gm_lb25;
                    }
gm_lb26:;
                    {
                        uint8_t t280 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                        uint8_t t281 = (uint8_t)(t280 == ((uint8_t)48ULL));
                        if (!t281) {
                            goto gm_lb27;
                        }
                        goto gm_lb25;
                    }
gm_lb27:;
                    {
                        uint8_t t282 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                        uint8_t t283 = (uint8_t)(t282 == ((uint8_t)49ULL));
                        if (!t283) {
                            goto gm_lb28;
                        }
                        goto gm_lb25;
                    }
gm_lb28:;
                    goto gm_lb24;
                }
gm_lb25:;
                {
                    {
                        {
                            void * t285 = gm_l0;
                            gm_t88rcucg1b7uk t286 = gm_l4;
                            gm_f_kind_htv6093((void *)&gm_l108, t285, GM_CONV(gm_csguankko4lmhd, t286));
                        }
                        uint8_t t287 = GM_LD(uint8_t, (((uint8_t *)&gm_l108) + 0));
                        uint8_t t288 = (uint8_t)(t287 == ((uint8_t)11ULL));
                        if (!t288) {
                            goto gm_lb30;
                        }
                        uint64_t t289 = GM_LD(uint64_t, (((uint8_t *)&gm_l108) + 8));
                        gm_l17 = t289;
                        gm_t88rcucg1b7uk t290 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l108) + 8) + 8));
                        gm_l18 = t290;
                        {
                            void * t292 = gm_l0;
                            gm_t88rcucg1b7uk t293 = gm_l18;
                            uint64_t t294 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t292, t293);
                            if (gm_unw.kind) {
                                goto gm_ll284;
                            }
                            uint64_t t295 = gm_f_us_cuv01fp(t294);
                            gm_l19 = t295;
                            void * t296 = gm_l0;
                            gm_t2lqu8jsj511d t297 = GM_CONV(gm_t2lqu8jsj511d, gm_f_mark_kpppm1j(t296));
                            gm_l20 = t297;
                            void * t298 = gm_l0;
                            uint64_t t299 = gm_l19;
                            uint64_t t300 = (uint64_t)t299;
                            gm_b16_8 t301 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t298, t300);
                            if (gm_unw.kind) {
                                goto gm_ll284;
                            }
                            gm_l21 = t301;
                            gm_b16_8 t302 = gm_l21;
                            void * t303 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t304 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t304)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t304, gm_srcns60k96jj1mt, 30, 27);
                            void * t305 = GM_LD(void *, (((uint8_t *)t303) + (uintptr_t)((uint64_t)0ULL) * 16));
                            uint64_t t306 = GM_LD(uint64_t, ((((uint8_t *)t303) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                            uint64_t t307 = gm_l19;
                            uint64_t t308 = (uintptr_t)((uint64_t)0ULL);
                            uint64_t t309 = (uintptr_t)t307;
                            if (t308 > t309 || t309 > (uintptr_t)t306) gm_trap_slice(t308, t309, t306, gm_srcns60k96jj1mt, 30, 27);
                            uint64_t t310 = ((uintptr_t)t307) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t311;
                            GM_ST(void *, (uint8_t *)&t311, (void *)(((uint8_t *)t305 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t311 + 8, (uintptr_t)(t310));
                            gm_b16_8 t312 = GM_LD(gm_b16_8, ((uint8_t *)&t311));
                            gm_f_copy_from_f7j6p05(t302, t312);
                            void * t313 = gm_l0;
                            uint64_t t314 = gm_l19;
                            uint64_t t315 = (uint64_t)t314;
                            gm_b16_8 t316 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t313, t315);
                            if (gm_unw.kind) {
                                goto gm_ll284;
                            }
                            gm_l22 = t316;
                            gm_trqfvmjtt4sij t317;
                            gm_f_list_fufbgf7((void *)&t317, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_ll284;
                            }
                            F.l23 = t317;
                            gm_l25 = ((uint64_t)1ULL);
                            uint64_t t318 = gm_l17;
                            uint64_t t319 = gm_f_us_cuv01fp(t318);
                            gm_l24 = t319;
                            {
                                for (;;) {
                                    uint64_t t320 = gm_l25;
                                    uint64_t t321 = gm_l24;
                                    uint8_t t322 = (t320 < t321);
                                    if (!t322) {
                                        goto gm_lb32;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t323 = gm_l25;
                                                gm_l26 = t323;
                                                void * t324 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                uint64_t t325 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t325)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t325, gm_srcns60k96jj1mt, 35, 22);
                                                void * t326 = GM_LD(void *, (((uint8_t *)t324) + (uintptr_t)((uint64_t)0ULL) * 16));
                                                uint64_t t327 = GM_LD(uint64_t, ((((uint8_t *)t324) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                                uint64_t t328 = gm_l26;
                                                uint64_t t329 = gm_l19;
                                                uint64_t r330; bool o331 = __builtin_mul_overflow(t328, t329, &r330);
                                                if (o331) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 35, 27);
                                                uint64_t t332 = r330;
                                                uint64_t t333 = gm_l26;
                                                uint64_t r334; bool o335 = __builtin_add_overflow(t333, ((uint64_t)1ULL), &r334);
                                                if (o335) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 35, 36);
                                                uint64_t t336 = r334;
                                                uint64_t t337 = gm_l19;
                                                uint64_t r338; bool o339 = __builtin_mul_overflow(t336, t337, &r338);
                                                if (o339) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 35, 35);
                                                uint64_t t340 = r338;
                                                uint64_t t341 = (uintptr_t)t332;
                                                uint64_t t342 = (uintptr_t)t340;
                                                if (t341 > t342 || t342 > (uintptr_t)t327) gm_trap_slice(t341, t342, t327, gm_srcns60k96jj1mt, 35, 22);
                                                uint64_t t343 = ((uintptr_t)t340) - (uintptr_t)t332;
                                                gm_b16_8 t344;
                                                GM_ST(void *, (uint8_t *)&t344, (void *)(((uint8_t *)t326 + (uintptr_t)t332 * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t344 + 8, (uintptr_t)(t343));
                                                gm_l27 = t344;
                                                gm_t8588ma2cr9d7 t345 = gm_l2;
                                                uint8_t t346 = GM_LD(uint8_t, (((uint8_t *)&t345) + 0));
                                                uint8_t t347 = (uint8_t)((t346 == ((uint8_t)47ULL)));
                                                gm_t8588ma2cr9d7 t348;
                                                GM_ST(uint8_t, (uint8_t *)&t348 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t348 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t348 + 4, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t348 + 8, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t348 + 0), ((uint8_t)47ULL));
                                                if (t347) {
                                                    void * t349 = gm_l0;
                                                    gm_tl874t2atnlh3 t350 = gm_l1;
                                                    gm_t9qkh0rsooc8d t351;
                                                    GM_ST(uint8_t, ((uint8_t *)&t351 + 0), ((uint8_t)0ULL));
                                                    gm_t88rcucg1b7uk t352 = gm_l18;
                                                    gm_t88rcucg1b7uk t353 = gm_l18;
                                                    gm_t88rcucg1b7uk t354 = gm_l18;
                                                    gm_b16_8 t355 = gm_l21;
                                                    gm_b16_8 t356 = gm_l27;
                                                    gm_b16_8 t357 = gm_l22;
                                                    gm_ts6oqppjh0ba3 t358;
                                                    GM_ST(uint8_t, ((uint8_t *)&t358 + 0), ((uint8_t)0ULL));
                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t358 + 1), t351);
                                                    gm_f_binop_nrsq3mp((void *)&gm_l109, (void *)NULL, cx, NULL, t349, t350, t358, t352, t353, t354, t355, t356, t357);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld291_1;
                                                    }
                                                    uint8_t t359 = (uint8_t)!((((uint8_t *)&gm_l109))[0] != 0);
                                                    if (t359) {
                                                    } else {
                                                        gm_t76123gfet73g t360 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l109) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                                        ((uint8_t *)&F.ret)[0] = 1;
                                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t360);
                                                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                                        goto gm_ld291_1;
                                                    }
                                                } else {
                                                    void * t361 = (void *)((uint8_t *)&F.l23);
                                                    gm_f_truncate_j7f0pmi(t361, ((uint64_t)0ULL));
                                                    void * t362 = (void *)((uint8_t *)&F.l23);
                                                    gm_b16_8 t363 = gm_l21;
                                                    gm_b0_1 t364 = gm_f_push_rluch9r((void *)NULL, cx, NULL, t362, t363);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld291_1;
                                                    }
                                                    void * t365 = (void *)((uint8_t *)&F.l23);
                                                    gm_b16_8 t366 = gm_l27;
                                                    gm_b0_1 t367 = gm_f_push_rluch9r((void *)NULL, cx, NULL, t365, t366);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld291_1;
                                                    }
                                                    gm_t8588ma2cr9d7 t368 = gm_l2;
                                                    uint8_t t369 = GM_LD(uint8_t, (((uint8_t *)&t368) + 0));
                                                    uint8_t t370 = (uint8_t)((t369 == ((uint8_t)48ULL)));
                                                    gm_t8588ma2cr9d7 t371;
                                                    GM_ST(uint8_t, (uint8_t *)&t371 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t371 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t371 + 4, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t371 + 8, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t371 + 0), ((uint8_t)48ULL));
                                                    if (t370) {
                                                        gm_t8588ma2cr9d7 t372;
                                                        GM_ST(uint8_t, (uint8_t *)&t372 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t372 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t372 + 4, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t372 + 8, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t372 + 0), ((uint8_t)17ULL));
                                                        gm_l28 = t372;
                                                    } else {
                                                        gm_t8588ma2cr9d7 t373;
                                                        GM_ST(uint8_t, (uint8_t *)&t373 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t373 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t373 + 4, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t373 + 8, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t373 + 0), ((uint8_t)18ULL));
                                                        gm_l28 = t373;
                                                    }
                                                    void * t374 = gm_l0;
                                                    gm_tl874t2atnlh3 t375 = gm_l1;
                                                    gm_t8588ma2cr9d7 t376 = gm_l28;
                                                    gm_t88rcucg1b7uk t377 = gm_l18;
                                                    gm_t88rcucg1b7uk t378 = gm_l18;
                                                    gm_t88rcucg1b7uk t379 = gm_l18;
                                                    gm_b16_8 t380 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
                                                    gm_b16_8 t381 = gm_l22;
                                                    gm_f_apply_builtin_41dffti((void *)&gm_l110, (void *)NULL, cx, NULL, t374, t375, t376, t377, t378, t379, t380, t381);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld291_1;
                                                    }
                                                    uint8_t t382 = (uint8_t)!((((uint8_t *)&gm_l110))[0] != 0);
                                                    if (t382) {
                                                    } else {
                                                        gm_t76123gfet73g t383 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l110) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                                        ((uint8_t *)&F.ret)[0] = 1;
                                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t383);
                                                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                                        goto gm_ld291_1;
                                                    }
                                                }
                                                gm_b16_8 t384 = gm_l21;
                                                gm_b16_8 t385 = gm_l22;
                                                gm_b16_8 t386 = GM_LD(gm_b16_8, ((uint8_t *)&t385));
                                                gm_f_copy_from_f7j6p05(t384, t386);
                                                goto gm_lb35;
                                            }
gm_lb36:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 34, 13);
                                        }
gm_lb35:;
                                    }
gm_lb34:;
                                    uint64_t t387 = gm_l25;
                                    uint64_t r388; bool o389 = __builtin_add_overflow(t387, ((uint64_t)1ULL), &r388);
                                    uint64_t t390 = r388;
                                    gm_l25 = t390;
                                }
                            }
gm_lb32:;
                            gm_b16_8 t391 = gm_l7;
                            gm_b16_8 t392 = gm_l21;
                            gm_b16_8 t393 = GM_LD(gm_b16_8, ((uint8_t *)&t392));
                            gm_f_copy_from_f7j6p05(t391, t393);
                            void * t394 = gm_l0;
                            gm_t2lqu8jsj511d t395 = gm_l20;
                            gm_f_release_jn5kqdi(t394, GM_CONV(gm_csc7lc6jlkqkuq, t395));
                        }
                        {
                            void * t396 = (void *)((uint8_t *)&F.l23);
                            gm_f_deinit_tq06jtm(t396);
                        }
                        goto gm_ls397;
gm_ld291_1:;
                        {
                            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
                            void * t398 = (void *)((uint8_t *)&F.l23);
                            gm_f_deinit_tq06jtm(t398);
                            gm_unw = gm_saved;
                        }
                        goto gm_ll284;
gm_ls397:;
gm_lb31:;
                        {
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
                    }
                    goto gm_ls399;
gm_ll284:;
                    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741853) { gm_unw.kind = GM_NONE; goto gm_lb30; }
                    goto gm_ll277;
gm_ls399:;
gm_lb30:;
                    {
                        void * t400 = gm_l0;
                        gm_tl874t2atnlh3 t401 = gm_l1;
                        gm_b16_8 t402;
                        GM_ST(void *, (uint8_t *)&t402, (void *)(gm_sm94b3smoinpd));
                        GM_ST(uintptr_t, (uint8_t *)&t402 + 8, (uintptr_t)(59));
                        gm_t76123gfet73g t403;
                        gm_f_trap_qh84l9d((void *)&t403, (void *)NULL, cx, NULL, t400, t401, t402);
                        if (gm_unw.kind) {
                            goto gm_ll277;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t403);
                        goto gm_fdone;
                    }
                    gm_tcfa6l7reoosn t404 = GM_ZERO(gm_tcfa6l7reoosn);
                    memmove(gm_out, ((uint8_t *)&t404), 32);
                    goto gm_fdone;
                }
gm_lb29:;
            }
            goto gm_ls405;
gm_ll277:;
            if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741847) { gm_unw.kind = GM_NONE; goto gm_lb24; }
            goto gm_lad;
gm_ls405:;
gm_lb24:;
        }
        {
            {
                uint8_t t406 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t407 = (uint8_t)(t406 == ((uint8_t)50ULL));
                if (!t407) {
                    goto gm_lb37;
                }
                gm_l29 = ((uint8_t)1);
                void * t408 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t409 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t409)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t409, gm_srcns60k96jj1mt, 52, 22);
                gm_b16_8 t410 = GM_LD(gm_b16_8, (((uint8_t *)t408) + (uintptr_t)((uint64_t)0ULL) * 16));
                gm_l30 = t410;
                gm_l31 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t411 = gm_l31;
                        uint64_t t412 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                        uint8_t t413 = (t411 < t412);
                        if (!t413) {
                            goto gm_lb38;
                        }
                        {
                            void * t414 = GM_LD(void *, ((uint8_t *)&gm_l30));
                            uint64_t t415 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                            uint64_t t416 = gm_l31;
                            {
                                {
                                    uint8_t t417 = GM_LD(uint8_t, (((uint8_t *)t414) + (uintptr_t)t416 * 1));
                                    gm_l32 = t417;
                                    uint8_t t418 = gm_l32;
                                    uint8_t t419 = ((t418 == ((uint8_t)0ULL)));
                                    if (t419) {
                                        gm_l29 = ((uint8_t)0);
                                    }
                                    goto gm_lb41;
                                }
gm_lb42:;
                                gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 52, 13);
                            }
gm_lb41:;
                        }
gm_lb40:;
                        uint64_t t420 = gm_l31;
                        uint64_t r421; bool o422 = __builtin_add_overflow(t420, ((uint64_t)1ULL), &r421);
                        uint64_t t423 = r421;
                        gm_l31 = t423;
                    }
                }
gm_lb38:;
                void * t424 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t425 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t425)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t425, gm_srcns60k96jj1mt, 55, 13);
                uint8_t t426 = gm_l29;
                if (t426) {
                    gm_l111 = ((uint8_t)1ULL);
                } else {
                    gm_l111 = ((uint8_t)0ULL);
                }
                uint8_t t427 = gm_l111;
                GM_ST(uint8_t, (((uint8_t *)t424) + (uintptr_t)((uint64_t)0ULL) * 1), t427);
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
gm_lb37:;
            {
                uint8_t t428 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t429 = (uint8_t)(t428 == ((uint8_t)51ULL));
                if (!t429) {
                    goto gm_lb43;
                }
                gm_l33 = ((uint8_t)0);
                void * t430 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t431 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t431)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t431, gm_srcns60k96jj1mt, 59, 22);
                gm_b16_8 t432 = GM_LD(gm_b16_8, (((uint8_t *)t430) + (uintptr_t)((uint64_t)0ULL) * 16));
                gm_l34 = t432;
                gm_l35 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t433 = gm_l35;
                        uint64_t t434 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                        uint8_t t435 = (t433 < t434);
                        if (!t435) {
                            goto gm_lb44;
                        }
                        {
                            void * t436 = GM_LD(void *, ((uint8_t *)&gm_l34));
                            uint64_t t437 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                            uint64_t t438 = gm_l35;
                            {
                                {
                                    uint8_t t439 = GM_LD(uint8_t, (((uint8_t *)t436) + (uintptr_t)t438 * 1));
                                    gm_l36 = t439;
                                    uint8_t t440 = gm_l36;
                                    uint8_t t441 = (!(t440 == ((uint8_t)0ULL)));
                                    if (t441) {
                                        gm_l33 = ((uint8_t)1);
                                    }
                                    goto gm_lb47;
                                }
gm_lb48:;
                                gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 59, 13);
                            }
gm_lb47:;
                        }
gm_lb46:;
                        uint64_t t442 = gm_l35;
                        uint64_t r443; bool o444 = __builtin_add_overflow(t442, ((uint64_t)1ULL), &r443);
                        uint64_t t445 = r443;
                        gm_l35 = t445;
                    }
                }
gm_lb44:;
                void * t446 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t447 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t447)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t447, gm_srcns60k96jj1mt, 62, 13);
                uint8_t t448 = gm_l33;
                if (t448) {
                    gm_l112 = ((uint8_t)1ULL);
                } else {
                    gm_l112 = ((uint8_t)0ULL);
                }
                uint8_t t449 = gm_l112;
                GM_ST(uint8_t, (((uint8_t *)t446) + (uintptr_t)((uint64_t)0ULL) * 1), t449);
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
gm_lb43:;
        }
        {
            {
                uint8_t t450 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t451 = (uint8_t)(t450 == ((uint8_t)53ULL));
                if (!t451) {
                    goto gm_lb49;
                }
                gm_b16_8 t452 = gm_l7;
                gm_f_fill_abmf5g5(t452, ((uint8_t)0ULL));
                void * t453 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t454 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t454)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t454, gm_srcns60k96jj1mt, 66, 35);
                gm_b16_8 t455 = GM_LD(gm_b16_8, (((uint8_t *)t453) + (uintptr_t)((uint64_t)0ULL) * 16));
                gm_b16_8 t456 = GM_LD(gm_b16_8, ((uint8_t *)&t455));
                gm_l37 = t456;
                gm_l38 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t457 = gm_l38;
                        uint64_t t458 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                        uint8_t t459 = (t457 < t458);
                        if (!t459) {
                            goto gm_lb50;
                        }
                        {
                            uint64_t t460 = gm_l38;
                            void * t461 = GM_LD(void *, ((uint8_t *)&gm_l37));
                            uint64_t t462 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                            uint64_t t463 = gm_l38;
                            uint8_t t464 = GM_LD(uint8_t, (((uint8_t *)t461) + (uintptr_t)t463 * 1));
                            gm_tf5srh4mp4b3i t465;
                            GM_ST(uint8_t, (uint8_t *)&t465 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t465 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t465 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t465 + 0), t460);
                            GM_ST(uint8_t, ((uint8_t *)&t465 + 8), t464);
                            gm_l113 = t465;
                            {
                                {
                                    uint64_t t466 = GM_LD(uint64_t, ((uint8_t *)&gm_l113));
                                    gm_l39 = t466;
                                    uint8_t t467 = GM_LD(uint8_t, (((uint8_t *)&gm_l113) + 8));
                                    gm_l40 = t467;
                                    uint8_t t468 = gm_l40;
                                    uint8_t t469 = (!(t468 == ((uint8_t)0ULL)));
                                    if (t469) {
                                        void * t470 = gm_l0;
                                        void * t471 = (void *)((uint8_t *)&gm_l41);
                                        void * t472 = gm_l0;
                                        void * t473 = gm_l0;
                                        gm_t88rcucg1b7uk t474 = gm_l3;
                                        gm_t88rcucg1b7uk t475 = GM_CONV(gm_t88rcucg1b7uk, gm_f_opt_inner_q4ga84u(t473, GM_CONV(gm_csguankko4lmhd, t474)));
                                        uint64_t t476 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t472, t475);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint64_t t477 = gm_f_us_cuv01fp(t476);
                                        uint64_t t478 = (uintptr_t)((uint64_t)0ULL);
                                        uint64_t t479 = (uintptr_t)t477;
                                        if (t478 > t479 || t479 > (uintptr_t)((uint64_t)8ULL)) gm_trap_slice(t478, t479, ((uint64_t)8ULL), gm_srcns60k96jj1mt, 69, 32);
                                        uint64_t t480 = ((uintptr_t)t477) - (uintptr_t)((uint64_t)0ULL);
                                        gm_b16_8 t481;
                                        GM_ST(void *, (uint8_t *)&t481, (void *)(((uint8_t *)t471 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t481 + 8, (uintptr_t)(t480));
                                        uint64_t t482 = gm_l39;
                                        unsigned __int128 t483 = (unsigned __int128)t482;
                                        gm_f_put_uint_cddin99(t470, t481, t483);
                                        void * t484 = gm_l0;
                                        gm_t88rcucg1b7uk t485 = gm_l3;
                                        gm_b16_8 t486 = gm_l7;
                                        void * t487 = (void *)((uint8_t *)&gm_l41);
                                        void * t488 = gm_l0;
                                        void * t489 = gm_l0;
                                        gm_t88rcucg1b7uk t490 = gm_l3;
                                        gm_t88rcucg1b7uk t491 = GM_CONV(gm_t88rcucg1b7uk, gm_f_opt_inner_q4ga84u(t489, GM_CONV(gm_csguankko4lmhd, t490)));
                                        uint64_t t492 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t488, t491);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint64_t t493 = gm_f_us_cuv01fp(t492);
                                        uint64_t t494 = (uintptr_t)((uint64_t)0ULL);
                                        uint64_t t495 = (uintptr_t)t493;
                                        if (t494 > t495 || t495 > (uintptr_t)((uint64_t)8ULL)) gm_trap_slice(t494, t495, ((uint64_t)8ULL), gm_srcns60k96jj1mt, 70, 46);
                                        uint64_t t496 = ((uintptr_t)t493) - (uintptr_t)((uint64_t)0ULL);
                                        gm_b16_8 t497;
                                        GM_ST(void *, (uint8_t *)&t497, (void *)(((uint8_t *)t487 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t497 + 8, (uintptr_t)(t496));
                                        gm_b16_8 t498 = GM_LD(gm_b16_8, ((uint8_t *)&t497));
                                        gm_b0_1 t499 = gm_f_make_some_tvb9ubk((void *)NULL, cx, NULL, t484, t485, t486, t498);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb50;
                                    }
                                    goto gm_lb53;
                                }
gm_lb54:;
                                gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 66, 13);
                            }
gm_lb53:;
                        }
gm_lb52:;
                        uint64_t t500 = gm_l38;
                        uint64_t r501; bool o502 = __builtin_add_overflow(t500, ((uint64_t)1ULL), &r501);
                        uint64_t t503 = r501;
                        gm_l38 = t503;
                    }
                }
gm_lb50:;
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
gm_lb49:;
        }
        {
            {
                uint8_t t504 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t505 = (uint8_t)(t504 == ((uint8_t)52ULL));
                if (!t505) {
                    goto gm_lb55;
                }
                gm_l42 = ((uint64_t)0ULL);
                void * t506 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t507 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t507)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t507, gm_srcns60k96jj1mt, 77, 22);
                gm_b16_8 t508 = GM_LD(gm_b16_8, (((uint8_t *)t506) + (uintptr_t)((uint64_t)0ULL) * 16));
                gm_l43 = t508;
                gm_l44 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t509 = gm_l44;
                        uint64_t t510 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                        uint8_t t511 = (t509 < t510);
                        if (!t511) {
                            goto gm_lb56;
                        }
                        {
                            void * t512 = GM_LD(void *, ((uint8_t *)&gm_l43));
                            uint64_t t513 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                            uint64_t t514 = gm_l44;
                            {
                                {
                                    uint8_t t515 = GM_LD(uint8_t, (((uint8_t *)t512) + (uintptr_t)t514 * 1));
                                    gm_l45 = t515;
                                    uint8_t t516 = gm_l45;
                                    uint8_t t517 = (!(t516 == ((uint8_t)0ULL)));
                                    if (t517) {
                                        uint64_t t518 = gm_l42;
                                        uint64_t r519; bool o520 = __builtin_add_overflow(t518, ((uint64_t)1ULL), &r519);
                                        if (o520) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 78, 33);
                                        uint64_t t521 = r519;
                                        gm_l42 = t521;
                                    }
                                    goto gm_lb59;
                                }
gm_lb60:;
                                gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 77, 13);
                            }
gm_lb59:;
                        }
gm_lb58:;
                        uint64_t t522 = gm_l44;
                        uint64_t r523; bool o524 = __builtin_add_overflow(t522, ((uint64_t)1ULL), &r523);
                        uint64_t t525 = r523;
                        gm_l44 = t525;
                    }
                }
gm_lb56:;
                void * t526 = gm_l0;
                gm_b16_8 t527 = gm_l7;
                uint64_t t528 = gm_l42;
                unsigned __int128 t529 = (unsigned __int128)t528;
                gm_f_put_uint_cddin99(t526, t527, t529);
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
gm_lb55:;
            {
                uint8_t t530 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t531 = (uint8_t)(t530 == ((uint8_t)54ULL));
                if (!t531) {
                    goto gm_lb61;
                }
                {
                    {
                        {
                            void * t532 = gm_l0;
                            gm_t88rcucg1b7uk t533 = gm_l5;
                            gm_f_kind_htv6093((void *)&gm_l114, t532, GM_CONV(gm_csguankko4lmhd, t533));
                        }
                        uint8_t t534 = GM_LD(uint8_t, (((uint8_t *)&gm_l114) + 0));
                        uint8_t t535 = (uint8_t)(t534 == ((uint8_t)11ULL));
                        if (!t535) {
                            goto gm_lb63;
                        }
                        uint64_t t536 = GM_LD(uint64_t, (((uint8_t *)&gm_l114) + 8));
                        gm_l46 = t536;
                        gm_t88rcucg1b7uk t537 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l114) + 8) + 8));
                        gm_l47 = t537;
                        void * t538 = gm_l0;
                        gm_t88rcucg1b7uk t539 = gm_l47;
                        uint64_t t540 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t538, t539);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t541 = gm_f_us_cuv01fp(t540);
                        gm_l48 = t541;
                        gm_b16_8 t542 = gm_l7;
                        void * t543 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t544 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t544)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t544, gm_srcns60k96jj1mt, 85, 27);
                        gm_b16_8 t545 = GM_LD(gm_b16_8, (((uint8_t *)t543) + (uintptr_t)((uint64_t)2ULL) * 16));
                        gm_b16_8 t546 = GM_LD(gm_b16_8, ((uint8_t *)&t545));
                        gm_f_copy_from_f7j6p05(t542, t546);
                        gm_l50 = ((uint64_t)0ULL);
                        uint64_t t547 = gm_l46;
                        uint64_t t548 = gm_f_us_cuv01fp(t547);
                        gm_l49 = t548;
                        {
                            for (;;) {
                                uint64_t t549 = gm_l50;
                                uint64_t t550 = gm_l49;
                                uint8_t t551 = (t549 < t550);
                                if (!t551) {
                                    goto gm_lb64;
                                }
                                {
                                    {
                                        {
                                            uint64_t t552 = gm_l50;
                                            gm_l51 = t552;
                                            void * t553 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                            uint64_t t554 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t554)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t554, gm_srcns60k96jj1mt, 87, 20);
                                            void * t555 = GM_LD(void *, (((uint8_t *)t553) + (uintptr_t)((uint64_t)0ULL) * 16));
                                            uint64_t t556 = GM_LD(uint64_t, ((((uint8_t *)t553) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                            uint64_t t557 = gm_l51;
                                            if ((uintptr_t)t557 >= (uintptr_t)(t556)) gm_trap_index((uintptr_t)t557, t556, gm_srcns60k96jj1mt, 87, 20);
                                            uint8_t t558 = GM_LD(uint8_t, (((uint8_t *)t555) + (uintptr_t)t557 * 1));
                                            uint8_t t559 = (!(t558 == ((uint8_t)0ULL)));
                                            if (t559) {
                                                void * t560 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                uint64_t t561 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                uint64_t t562 = gm_l51;
                                                uint64_t t563 = gm_l48;
                                                uint64_t r564; bool o565 = __builtin_mul_overflow(t562, t563, &r564);
                                                if (o565) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 87, 43);
                                                uint64_t t566 = r564;
                                                uint64_t t567 = gm_l51;
                                                uint64_t r568; bool o569 = __builtin_add_overflow(t567, ((uint64_t)1ULL), &r568);
                                                if (o569) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 87, 52);
                                                uint64_t t570 = r568;
                                                uint64_t t571 = gm_l48;
                                                uint64_t r572; bool o573 = __builtin_mul_overflow(t570, t571, &r572);
                                                if (o573) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 87, 51);
                                                uint64_t t574 = r572;
                                                uint64_t t575 = (uintptr_t)t566;
                                                uint64_t t576 = (uintptr_t)t574;
                                                if (t575 > t576 || t576 > (uintptr_t)t561) gm_trap_slice(t575, t576, t561, gm_srcns60k96jj1mt, 87, 39);
                                                uint64_t t577 = ((uintptr_t)t574) - (uintptr_t)t566;
                                                gm_b16_8 t578;
                                                GM_ST(void *, (uint8_t *)&t578, (void *)(((uint8_t *)t560 + (uintptr_t)t566 * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t578 + 8, (uintptr_t)(t577));
                                                void * t579 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                uint64_t t580 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t580)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t580, gm_srcns60k96jj1mt, 87, 75);
                                                void * t581 = GM_LD(void *, (((uint8_t *)t579) + (uintptr_t)((uint64_t)1ULL) * 16));
                                                uint64_t t582 = GM_LD(uint64_t, ((((uint8_t *)t579) + (uintptr_t)((uint64_t)1ULL) * 16) + 8));
                                                uint64_t t583 = gm_l51;
                                                uint64_t t584 = gm_l48;
                                                uint64_t r585; bool o586 = __builtin_mul_overflow(t583, t584, &r585);
                                                if (o586) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 87, 80);
                                                uint64_t t587 = r585;
                                                uint64_t t588 = gm_l51;
                                                uint64_t r589; bool o590 = __builtin_add_overflow(t588, ((uint64_t)1ULL), &r589);
                                                if (o590) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 87, 89);
                                                uint64_t t591 = r589;
                                                uint64_t t592 = gm_l48;
                                                uint64_t r593; bool o594 = __builtin_mul_overflow(t591, t592, &r593);
                                                if (o594) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 87, 88);
                                                uint64_t t595 = r593;
                                                uint64_t t596 = (uintptr_t)t587;
                                                uint64_t t597 = (uintptr_t)t595;
                                                if (t596 > t597 || t597 > (uintptr_t)t582) gm_trap_slice(t596, t597, t582, gm_srcns60k96jj1mt, 87, 75);
                                                uint64_t t598 = ((uintptr_t)t595) - (uintptr_t)t587;
                                                gm_b16_8 t599;
                                                GM_ST(void *, (uint8_t *)&t599, (void *)(((uint8_t *)t581 + (uintptr_t)t587 * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t599 + 8, (uintptr_t)(t598));
                                                gm_b16_8 t600 = GM_LD(gm_b16_8, ((uint8_t *)&t599));
                                                gm_f_copy_from_f7j6p05(t578, t600);
                                            }
                                            goto gm_lb67;
                                        }
gm_lb68:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 86, 13);
                                    }
gm_lb67:;
                                }
gm_lb66:;
                                uint64_t t601 = gm_l50;
                                uint64_t r602; bool o603 = __builtin_add_overflow(t601, ((uint64_t)1ULL), &r602);
                                uint64_t t604 = r602;
                                gm_l50 = t604;
                            }
                        }
gm_lb64:;
                        {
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
                    }
gm_lb63:;
                    {
                        void * t605 = gm_l0;
                        gm_tl874t2atnlh3 t606 = gm_l1;
                        gm_b16_8 t607;
                        GM_ST(void *, (uint8_t *)&t607, (void *)(gm_spqlqjii789ln));
                        GM_ST(uintptr_t, (uint8_t *)&t607 + 8, (uintptr_t)(56));
                        gm_t76123gfet73g t608;
                        gm_f_trap_qh84l9d((void *)&t608, (void *)NULL, cx, NULL, t605, t606, t607);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t608);
                        goto gm_fdone;
                    }
                    gm_tcfa6l7reoosn t609 = GM_ZERO(gm_tcfa6l7reoosn);
                    memmove(gm_out, ((uint8_t *)&t609), 32);
                    goto gm_fdone;
                }
gm_lb62:;
            }
gm_lb61:;
        }
        {
            {
                {
                    {
                        uint8_t t611 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                        uint8_t t612 = (uint8_t)(t611 == ((uint8_t)55ULL));
                        if (!t612) {
                            goto gm_lb71;
                        }
                        goto gm_lb70;
                    }
gm_lb71:;
                    {
                        uint8_t t613 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                        uint8_t t614 = (uint8_t)(t613 == ((uint8_t)56ULL));
                        if (!t614) {
                            goto gm_lb72;
                        }
                        goto gm_lb70;
                    }
gm_lb72:;
                    {
                        uint8_t t615 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                        uint8_t t616 = (uint8_t)(t615 == ((uint8_t)57ULL));
                        if (!t616) {
                            goto gm_lb73;
                        }
                        goto gm_lb70;
                    }
gm_lb73:;
                    goto gm_lb69;
                }
gm_lb70:;
                {
                    {
                        {
                            void * t618 = gm_l0;
                            gm_t88rcucg1b7uk t619 = gm_l4;
                            gm_f_kind_htv6093((void *)&gm_l115, t618, GM_CONV(gm_csguankko4lmhd, t619));
                        }
                        uint8_t t620 = GM_LD(uint8_t, (((uint8_t *)&gm_l115) + 0));
                        uint8_t t621 = (uint8_t)(t620 == ((uint8_t)11ULL));
                        if (!t621) {
                            goto gm_lb75;
                        }
                        uint64_t t622 = GM_LD(uint64_t, (((uint8_t *)&gm_l115) + 8));
                        gm_l52 = t622;
                        gm_t88rcucg1b7uk t623 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l115) + 8) + 8));
                        gm_l53 = t623;
                        {
                            void * t625 = gm_l0;
                            gm_t88rcucg1b7uk t626 = gm_l53;
                            uint64_t t627 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t625, t626);
                            if (gm_unw.kind) {
                                goto gm_ll617;
                            }
                            uint64_t t628 = gm_f_us_cuv01fp(t627);
                            gm_l54 = t628;
                            {
                                {
                                    uint8_t t629 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                    uint8_t t630 = (uint8_t)(t629 == ((uint8_t)55ULL));
                                    if (!t630) {
                                        goto gm_lb78;
                                    }
                                    gm_t8588ma2cr9d7 t631;
                                    GM_ST(uint8_t, (uint8_t *)&t631 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t631 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t631 + 4, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t631 + 8, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t631 + 0), ((uint8_t)17ULL));
                                    gm_l55 = t631;
                                    goto gm_lb77;
                                }
gm_lb78:;
                                {
                                    uint8_t t632 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                    uint8_t t633 = (uint8_t)(t632 == ((uint8_t)56ULL));
                                    if (!t633) {
                                        goto gm_lb79;
                                    }
                                    gm_t8588ma2cr9d7 t634;
                                    GM_ST(uint8_t, (uint8_t *)&t634 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t634 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t634 + 4, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t634 + 8, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t634 + 0), ((uint8_t)18ULL));
                                    gm_l55 = t634;
                                    goto gm_lb77;
                                }
gm_lb79:;
                                {
                                    gm_t8588ma2cr9d7 t635;
                                    GM_ST(uint8_t, (uint8_t *)&t635 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t635 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t635 + 4, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t635 + 8, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t635 + 0), ((uint8_t)20ULL));
                                    gm_l55 = t635;
                                    goto gm_lb77;
                                }
gm_lb80:;
                                gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 93, 35);
                            }
gm_lb77:;
                            gm_trqfvmjtt4sij t636;
                            gm_f_list_fufbgf7((void *)&t636, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_ll617;
                            }
                            F.l56 = t636;
                            gm_l58 = ((uint64_t)0ULL);
                            uint64_t t637 = gm_l52;
                            uint64_t t638 = gm_f_us_cuv01fp(t637);
                            gm_l57 = t638;
                            {
                                for (;;) {
                                    uint64_t t639 = gm_l58;
                                    uint64_t t640 = gm_l57;
                                    uint8_t t641 = (t639 < t640);
                                    if (!t641) {
                                        goto gm_lb81;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t642 = gm_l58;
                                                gm_l59 = t642;
                                                void * t643 = (void *)((uint8_t *)&F.l56);
                                                gm_f_truncate_j7f0pmi(t643, ((uint64_t)0ULL));
                                                gm_b16_8 t644 = gm_l6;
                                                gm_l60 = t644;
                                                gm_l61 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t645 = gm_l61;
                                                        uint64_t t646 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                                                        uint8_t t647 = (t645 < t646);
                                                        if (!t647) {
                                                            goto gm_lb86;
                                                        }
                                                        {
                                                            void * t648 = GM_LD(void *, ((uint8_t *)&gm_l60));
                                                            uint64_t t649 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                                                            uint64_t t650 = gm_l61;
                                                            {
                                                                {
                                                                    gm_b16_8 t651 = GM_LD(gm_b16_8, (((uint8_t *)t648) + (uintptr_t)t650 * 16));
                                                                    gm_l62 = t651;
                                                                    void * t652 = (void *)((uint8_t *)&F.l56);
                                                                    void * t653 = GM_LD(void *, ((uint8_t *)&gm_l62));
                                                                    uint64_t t654 = GM_LD(uint64_t, (((uint8_t *)&gm_l62) + 8));
                                                                    uint64_t t655 = gm_l59;
                                                                    uint64_t t656 = gm_l54;
                                                                    uint64_t r657; bool o658 = __builtin_mul_overflow(t655, t656, &r657);
                                                                    if (o658) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 102, 42);
                                                                    uint64_t t659 = r657;
                                                                    uint64_t t660 = gm_l59;
                                                                    uint64_t r661; bool o662 = __builtin_add_overflow(t660, ((uint64_t)1ULL), &r661);
                                                                    if (o662) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 102, 51);
                                                                    uint64_t t663 = r661;
                                                                    uint64_t t664 = gm_l54;
                                                                    uint64_t r665; bool o666 = __builtin_mul_overflow(t663, t664, &r665);
                                                                    if (o666) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 102, 50);
                                                                    uint64_t t667 = r665;
                                                                    uint64_t t668 = (uintptr_t)t659;
                                                                    uint64_t t669 = (uintptr_t)t667;
                                                                    if (t668 > t669 || t669 > (uintptr_t)t654) gm_trap_slice(t668, t669, t654, gm_srcns60k96jj1mt, 102, 40);
                                                                    uint64_t t670 = ((uintptr_t)t667) - (uintptr_t)t659;
                                                                    gm_b16_8 t671;
                                                                    GM_ST(void *, (uint8_t *)&t671, (void *)(((uint8_t *)t653 + (uintptr_t)t659 * 1)));
                                                                    GM_ST(uintptr_t, (uint8_t *)&t671 + 8, (uintptr_t)(t670));
                                                                    gm_b0_1 t672 = gm_f_push_rluch9r((void *)NULL, cx, NULL, t652, t671);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ld624_1;
                                                                    }
                                                                    goto gm_lb89;
                                                                }
gm_lb90:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 102, 17);
                                                            }
gm_lb89:;
                                                        }
gm_lb88:;
                                                        uint64_t t673 = gm_l61;
                                                        uint64_t r674; bool o675 = __builtin_add_overflow(t673, ((uint64_t)1ULL), &r674);
                                                        uint64_t t676 = r674;
                                                        gm_l61 = t676;
                                                    }
                                                }
gm_lb86:;
                                                void * t677 = gm_l0;
                                                gm_tl874t2atnlh3 t678 = gm_l1;
                                                gm_t8588ma2cr9d7 t679 = gm_l55;
                                                gm_t88rcucg1b7uk t680 = gm_l53;
                                                gm_t88rcucg1b7uk t681 = gm_l53;
                                                gm_t88rcucg1b7uk t682 = gm_l53;
                                                gm_b16_8 t683 = GM_LD(gm_b16_8, ((uint8_t *)&F.l56));
                                                void * t684 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                uint64_t t685 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                uint64_t t686 = gm_l59;
                                                uint64_t t687 = gm_l54;
                                                uint64_t r688; bool o689 = __builtin_mul_overflow(t686, t687, &r688);
                                                if (o689) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 103, 85);
                                                uint64_t t690 = r688;
                                                uint64_t t691 = gm_l59;
                                                uint64_t r692; bool o693 = __builtin_add_overflow(t691, ((uint64_t)1ULL), &r692);
                                                if (o693) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 103, 94);
                                                uint64_t t694 = r692;
                                                uint64_t t695 = gm_l54;
                                                uint64_t r696; bool o697 = __builtin_mul_overflow(t694, t695, &r696);
                                                if (o697) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 103, 93);
                                                uint64_t t698 = r696;
                                                uint64_t t699 = (uintptr_t)t690;
                                                uint64_t t700 = (uintptr_t)t698;
                                                if (t699 > t700 || t700 > (uintptr_t)t685) gm_trap_slice(t699, t700, t685, gm_srcns60k96jj1mt, 103, 81);
                                                uint64_t t701 = ((uintptr_t)t698) - (uintptr_t)t690;
                                                gm_b16_8 t702;
                                                GM_ST(void *, (uint8_t *)&t702, (void *)(((uint8_t *)t684 + (uintptr_t)t690 * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t702 + 8, (uintptr_t)(t701));
                                                gm_f_apply_builtin_41dffti((void *)&gm_l116, (void *)NULL, cx, NULL, t677, t678, t679, t680, t681, t682, t683, t702);
                                                if (gm_unw.kind) {
                                                    goto gm_ld624_1;
                                                }
                                                uint8_t t703 = (uint8_t)!((((uint8_t *)&gm_l116))[0] != 0);
                                                if (t703) {
                                                } else {
                                                    gm_t76123gfet73g t704 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l116) + 8));
                                                    GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                                    ((uint8_t *)&F.ret)[0] = 1;
                                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t704);
                                                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                                    goto gm_ld624_1;
                                                }
                                                goto gm_lb84;
                                            }
gm_lb85:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 100, 13);
                                        }
gm_lb84:;
                                    }
gm_lb83:;
                                    uint64_t t705 = gm_l58;
                                    uint64_t r706; bool o707 = __builtin_add_overflow(t705, ((uint64_t)1ULL), &r706);
                                    uint64_t t708 = r706;
                                    gm_l58 = t708;
                                }
                            }
gm_lb81:;
                        }
                        {
                            void * t709 = (void *)((uint8_t *)&F.l56);
                            gm_f_deinit_tq06jtm(t709);
                        }
                        goto gm_ls710;
gm_ld624_1:;
                        {
                            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
                            void * t711 = (void *)((uint8_t *)&F.l56);
                            gm_f_deinit_tq06jtm(t711);
                            gm_unw = gm_saved;
                        }
                        goto gm_ll617;
gm_ls710:;
gm_lb76:;
                        {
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
                    }
                    goto gm_ls712;
gm_ll617:;
                    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741898) { gm_unw.kind = GM_NONE; goto gm_lb75; }
                    goto gm_ll610;
gm_ls712:;
gm_lb75:;
                    {
                        void * t713 = gm_l0;
                        gm_tl874t2atnlh3 t714 = gm_l1;
                        gm_b16_8 t715;
                        GM_ST(void *, (uint8_t *)&t715, (void *)(gm_scqqkvgm1j3cs));
                        GM_ST(uintptr_t, (uint8_t *)&t715 + 8, (uintptr_t)(64));
                        gm_t76123gfet73g t716;
                        gm_f_trap_qh84l9d((void *)&t716, (void *)NULL, cx, NULL, t713, t714, t715);
                        if (gm_unw.kind) {
                            goto gm_ll610;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t716);
                        goto gm_fdone;
                    }
                    gm_tcfa6l7reoosn t717 = GM_ZERO(gm_tcfa6l7reoosn);
                    memmove(gm_out, ((uint8_t *)&t717), 32);
                    goto gm_fdone;
                }
gm_lb74:;
            }
            goto gm_ls718;
gm_ll610:;
            if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741892) { gm_unw.kind = GM_NONE; goto gm_lb69; }
            goto gm_lad;
gm_ls718:;
gm_lb69:;
        }
        {
            {
                uint8_t t719 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t720 = (uint8_t)(t719 == ((uint8_t)58ULL));
                if (!t720) {
                    goto gm_lb91;
                }
                {
                    {
                        void * t721 = gm_l0;
                        gm_t88rcucg1b7uk t722 = gm_l4;
                        gm_f_kind_htv6093((void *)&gm_l117, t721, GM_CONV(gm_csguankko4lmhd, t722));
                        uint8_t t723 = GM_LD(uint8_t, (((uint8_t *)&gm_l117) + 0));
                        uint8_t t724 = (uint8_t)(t723 == ((uint8_t)11ULL));
                        if (!t724) {
                            goto gm_lb93;
                        }
                        uint64_t t725 = GM_LD(uint64_t, (((uint8_t *)&gm_l117) + 8));
                        gm_l63 = t725;
                        gm_t88rcucg1b7uk t726 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l117) + 8) + 8));
                        gm_l64 = t726;
                        {
                            {
                                {
                                    void * t727 = gm_l0;
                                    gm_t88rcucg1b7uk t728 = gm_l3;
                                    gm_f_kind_htv6093((void *)&gm_l118, t727, GM_CONV(gm_csguankko4lmhd, t728));
                                }
                                uint8_t t729 = GM_LD(uint8_t, (((uint8_t *)&gm_l118) + 0));
                                uint8_t t730 = (uint8_t)(t729 == ((uint8_t)11ULL));
                                if (!t730) {
                                    goto gm_lb95;
                                }
                                gm_t88rcucg1b7uk t731 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l118) + 8) + 8));
                                gm_l65 = t731;
                                void * t732 = gm_l0;
                                gm_t88rcucg1b7uk t733 = gm_l64;
                                uint64_t t734 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t732, t733);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t t735 = gm_f_us_cuv01fp(t734);
                                gm_l66 = t735;
                                void * t736 = gm_l0;
                                gm_t88rcucg1b7uk t737 = gm_l65;
                                uint64_t t738 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t736, t737);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t t739 = gm_f_us_cuv01fp(t738);
                                gm_l67 = t739;
                                {
                                    void * t740 = gm_l0;
                                    gm_t88rcucg1b7uk t741 = gm_l65;
                                    gm_f_kind_htv6093((void *)&gm_l120, t740, GM_CONV(gm_csguankko4lmhd, t741));
                                }
                                {
                                    {
                                        uint8_t t742 = GM_LD(uint8_t, (((uint8_t *)&gm_l120) + 0));
                                        uint8_t t743 = (uint8_t)(t742 == ((uint8_t)3ULL));
                                        if (!t743) {
                                            goto gm_lb97;
                                        }
                                        gm_l119 = ((uint8_t)1);
                                        goto gm_lb96;
                                    }
gm_lb97:;
                                    {
                                        gm_l119 = ((uint8_t)0);
                                        goto gm_lb96;
                                    }
gm_lb98:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 111, 35);
                                }
gm_lb96:;
                                uint8_t t744 = gm_l119;
                                if (t744) {
                                    gm_t8588ma2cr9d7 t745;
                                    GM_ST(uint8_t, (uint8_t *)&t745 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t745 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t745 + 4, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t745 + 8, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t745 + 0), ((uint8_t)3ULL));
                                    gm_l68 = t745;
                                } else {
                                    gm_t8588ma2cr9d7 t746;
                                    GM_ST(uint8_t, (uint8_t *)&t746 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t746 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t746 + 4, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t746 + 8, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t746 + 0), ((uint8_t)0ULL));
                                    gm_l68 = t746;
                                }
                                gm_l70 = ((uint64_t)0ULL);
                                uint64_t t747 = gm_l63;
                                uint64_t t748 = gm_f_us_cuv01fp(t747);
                                gm_l69 = t748;
                                {
                                    for (;;) {
                                        uint64_t t749 = gm_l70;
                                        uint64_t t750 = gm_l69;
                                        uint8_t t751 = (t749 < t750);
                                        if (!t751) {
                                            goto gm_lb99;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t752 = gm_l70;
                                                    gm_l71 = t752;
                                                    void * t753 = gm_l0;
                                                    gm_tl874t2atnlh3 t754 = gm_l1;
                                                    gm_t8588ma2cr9d7 t755 = gm_l68;
                                                    gm_t88rcucg1b7uk t756 = gm_l64;
                                                    gm_t88rcucg1b7uk t757 = gm_l65;
                                                    void * t758 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                    uint64_t t759 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t759)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t759, gm_srcns60k96jj1mt, 112, 68);
                                                    void * t760 = GM_LD(void *, (((uint8_t *)t758) + (uintptr_t)((uint64_t)0ULL) * 16));
                                                    uint64_t t761 = GM_LD(uint64_t, ((((uint8_t *)t758) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                                    uint64_t t762 = gm_l71;
                                                    uint64_t t763 = gm_l66;
                                                    uint64_t r764; bool o765 = __builtin_mul_overflow(t762, t763, &r764);
                                                    if (o765) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 112, 73);
                                                    uint64_t t766 = r764;
                                                    uint64_t t767 = gm_l71;
                                                    uint64_t r768; bool o769 = __builtin_add_overflow(t767, ((uint64_t)1ULL), &r768);
                                                    if (o769) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 112, 83);
                                                    uint64_t t770 = r768;
                                                    uint64_t t771 = gm_l66;
                                                    uint64_t r772; bool o773 = __builtin_mul_overflow(t770, t771, &r772);
                                                    if (o773) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 112, 82);
                                                    uint64_t t774 = r772;
                                                    uint64_t t775 = (uintptr_t)t766;
                                                    uint64_t t776 = (uintptr_t)t774;
                                                    if (t775 > t776 || t776 > (uintptr_t)t761) gm_trap_slice(t775, t776, t761, gm_srcns60k96jj1mt, 112, 68);
                                                    uint64_t t777 = ((uintptr_t)t774) - (uintptr_t)t766;
                                                    gm_b16_8 t778;
                                                    GM_ST(void *, (uint8_t *)&t778, (void *)(((uint8_t *)t760 + (uintptr_t)t766 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t778 + 8, (uintptr_t)(t777));
                                                    gm_b16_8 t779 = GM_LD(gm_b16_8, ((uint8_t *)&t778));
                                                    void * t780 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                    uint64_t t781 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                    uint64_t t782 = gm_l71;
                                                    uint64_t t783 = gm_l67;
                                                    uint64_t r784; bool o785 = __builtin_mul_overflow(t782, t783, &r784);
                                                    if (o785) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 112, 102);
                                                    uint64_t t786 = r784;
                                                    uint64_t t787 = gm_l71;
                                                    uint64_t r788; bool o789 = __builtin_add_overflow(t787, ((uint64_t)1ULL), &r788);
                                                    if (o789) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 112, 112);
                                                    uint64_t t790 = r788;
                                                    uint64_t t791 = gm_l67;
                                                    uint64_t r792; bool o793 = __builtin_mul_overflow(t790, t791, &r792);
                                                    if (o793) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 112, 111);
                                                    uint64_t t794 = r792;
                                                    uint64_t t795 = (uintptr_t)t786;
                                                    uint64_t t796 = (uintptr_t)t794;
                                                    if (t795 > t796 || t796 > (uintptr_t)t781) gm_trap_slice(t795, t796, t781, gm_srcns60k96jj1mt, 112, 98);
                                                    uint64_t t797 = ((uintptr_t)t794) - (uintptr_t)t786;
                                                    gm_b16_8 t798;
                                                    GM_ST(void *, (uint8_t *)&t798, (void *)(((uint8_t *)t780 + (uintptr_t)t786 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t798 + 8, (uintptr_t)(t797));
                                                    gm_f_convert_is6an2k((void *)&gm_l121, (void *)NULL, cx, NULL, t753, t754, t755, t756, t757, t779, t798);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint8_t t799 = (uint8_t)!((((uint8_t *)&gm_l121))[0] != 0);
                                                    if (t799) {
                                                    } else {
                                                        gm_t76123gfet73g t800 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l121) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t800);
                                                        goto gm_fdone;
                                                    }
                                                    goto gm_lb102;
                                                }
gm_lb103:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 112, 13);
                                            }
gm_lb102:;
                                        }
gm_lb101:;
                                        uint64_t t801 = gm_l70;
                                        uint64_t r802; bool o803 = __builtin_add_overflow(t801, ((uint64_t)1ULL), &r802);
                                        uint64_t t804 = r802;
                                        gm_l70 = t804;
                                    }
                                }
gm_lb99:;
                                {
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
                            }
gm_lb95:;
                            {
                                void * t805 = gm_l0;
                                gm_tl874t2atnlh3 t806 = gm_l1;
                                gm_b16_8 t807;
                                GM_ST(void *, (uint8_t *)&t807, (void *)(gm_smsrao7h22muv));
                                GM_ST(uintptr_t, (uint8_t *)&t807 + 8, (uintptr_t)(60));
                                gm_t76123gfet73g t808;
                                gm_f_trap_qh84l9d((void *)&t808, (void *)NULL, cx, NULL, t805, t806, t807);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t808);
                                goto gm_fdone;
                            }
                            gm_tcfa6l7reoosn t809 = GM_ZERO(gm_tcfa6l7reoosn);
                            memmove(gm_out, ((uint8_t *)&t809), 32);
                            goto gm_fdone;
                        }
gm_lb94:;
                    }
gm_lb93:;
                    {
                        void * t810 = gm_l0;
                        gm_tl874t2atnlh3 t811 = gm_l1;
                        gm_b16_8 t812;
                        GM_ST(void *, (uint8_t *)&t812, (void *)(gm_spnr4ftjbm9m9));
                        GM_ST(uintptr_t, (uint8_t *)&t812 + 8, (uintptr_t)(60));
                        gm_t76123gfet73g t813;
                        gm_f_trap_qh84l9d((void *)&t813, (void *)NULL, cx, NULL, t810, t811, t812);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t813);
                        goto gm_fdone;
                    }
                    gm_tcfa6l7reoosn t814 = GM_ZERO(gm_tcfa6l7reoosn);
                    memmove(gm_out, ((uint8_t *)&t814), 32);
                    goto gm_fdone;
                }
gm_lb92:;
            }
gm_lb91:;
        }
        {
            {
                uint8_t t815 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t816 = (uint8_t)(t815 == ((uint8_t)59ULL));
                if (!t816) {
                    goto gm_lb104;
                }
                gm_t9qkh0rsooc8d t817 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l2) + 4));
                gm_l72 = t817;
                {
                    {
                        void * t818 = gm_l0;
                        gm_t88rcucg1b7uk t819 = gm_l4;
                        gm_f_kind_htv6093((void *)&gm_l122, t818, GM_CONV(gm_csguankko4lmhd, t819));
                        uint8_t t820 = GM_LD(uint8_t, (((uint8_t *)&gm_l122) + 0));
                        uint8_t t821 = (uint8_t)(t820 == ((uint8_t)11ULL));
                        if (!t821) {
                            goto gm_lb106;
                        }
                        uint64_t t822 = GM_LD(uint64_t, (((uint8_t *)&gm_l122) + 8));
                        gm_l73 = t822;
                        gm_t88rcucg1b7uk t823 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l122) + 8) + 8));
                        gm_l74 = t823;
                        {
                            {
                                {
                                    void * t824 = gm_l0;
                                    gm_t88rcucg1b7uk t825 = gm_l3;
                                    gm_f_kind_htv6093((void *)&gm_l123, t824, GM_CONV(gm_csguankko4lmhd, t825));
                                }
                                uint8_t t826 = GM_LD(uint8_t, (((uint8_t *)&gm_l123) + 0));
                                uint8_t t827 = (uint8_t)(t826 == ((uint8_t)11ULL));
                                if (!t827) {
                                    goto gm_lb108;
                                }
                                gm_t88rcucg1b7uk t828 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l123) + 8) + 8));
                                gm_l75 = t828;
                                void * t829 = gm_l0;
                                gm_t88rcucg1b7uk t830 = gm_l74;
                                uint64_t t831 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t829, t830);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t t832 = gm_f_us_cuv01fp(t831);
                                gm_l76 = t832;
                                void * t833 = gm_l0;
                                gm_t88rcucg1b7uk t834 = gm_l75;
                                uint64_t t835 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t833, t834);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t t836 = gm_f_us_cuv01fp(t835);
                                gm_l77 = t836;
                                gm_t9qkh0rsooc8d t837 = gm_l72;
                                gm_t8588ma2cr9d7 t838 = gm_f_lane_scalar_hgnqjfe(t837);
                                gm_l78 = t838;
                                gm_l80 = ((uint64_t)0ULL);
                                uint64_t t839 = gm_l73;
                                uint64_t t840 = gm_f_us_cuv01fp(t839);
                                gm_l79 = t840;
                                {
                                    for (;;) {
                                        uint64_t t841 = gm_l80;
                                        uint64_t t842 = gm_l79;
                                        uint8_t t843 = (t841 < t842);
                                        if (!t843) {
                                            goto gm_lb109;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t844 = gm_l80;
                                                    gm_l81 = t844;
                                                    void * t845 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                    uint64_t t846 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t846)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t846, gm_srcns60k96jj1mt, 121, 22);
                                                    void * t847 = GM_LD(void *, (((uint8_t *)t845) + (uintptr_t)((uint64_t)0ULL) * 16));
                                                    uint64_t t848 = GM_LD(uint64_t, ((((uint8_t *)t845) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                                    uint64_t t849 = gm_l81;
                                                    uint64_t t850 = gm_l76;
                                                    uint64_t r851; bool o852 = __builtin_mul_overflow(t849, t850, &r851);
                                                    if (o852) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 121, 27);
                                                    uint64_t t853 = r851;
                                                    uint64_t t854 = gm_l81;
                                                    uint64_t r855; bool o856 = __builtin_add_overflow(t854, ((uint64_t)1ULL), &r855);
                                                    if (o856) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 121, 37);
                                                    uint64_t t857 = r855;
                                                    uint64_t t858 = gm_l76;
                                                    uint64_t r859; bool o860 = __builtin_mul_overflow(t857, t858, &r859);
                                                    if (o860) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 121, 36);
                                                    uint64_t t861 = r859;
                                                    uint64_t t862 = (uintptr_t)t853;
                                                    uint64_t t863 = (uintptr_t)t861;
                                                    if (t862 > t863 || t863 > (uintptr_t)t848) gm_trap_slice(t862, t863, t848, gm_srcns60k96jj1mt, 121, 22);
                                                    uint64_t t864 = ((uintptr_t)t861) - (uintptr_t)t853;
                                                    gm_b16_8 t865;
                                                    GM_ST(void *, (uint8_t *)&t865, (void *)(((uint8_t *)t847 + (uintptr_t)t853 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t865 + 8, (uintptr_t)(t864));
                                                    gm_l82 = t865;
                                                    void * t866 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                    uint64_t t867 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                    uint64_t t868 = gm_l81;
                                                    uint64_t t869 = gm_l77;
                                                    uint64_t r870; bool o871 = __builtin_mul_overflow(t868, t869, &r870);
                                                    if (o871) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 122, 26);
                                                    uint64_t t872 = r870;
                                                    uint64_t t873 = gm_l81;
                                                    uint64_t r874; bool o875 = __builtin_add_overflow(t873, ((uint64_t)1ULL), &r874);
                                                    if (o875) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 122, 36);
                                                    uint64_t t876 = r874;
                                                    uint64_t t877 = gm_l77;
                                                    uint64_t r878; bool o879 = __builtin_mul_overflow(t876, t877, &r878);
                                                    if (o879) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 122, 35);
                                                    uint64_t t880 = r878;
                                                    uint64_t t881 = (uintptr_t)t872;
                                                    uint64_t t882 = (uintptr_t)t880;
                                                    if (t881 > t882 || t882 > (uintptr_t)t867) gm_trap_slice(t881, t882, t867, gm_srcns60k96jj1mt, 122, 22);
                                                    uint64_t t883 = ((uintptr_t)t880) - (uintptr_t)t872;
                                                    gm_b16_8 t884;
                                                    GM_ST(void *, (uint8_t *)&t884, (void *)(((uint8_t *)t866 + (uintptr_t)t872 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t884 + 8, (uintptr_t)(t883));
                                                    gm_l83 = t884;
                                                    gm_t9qkh0rsooc8d t885 = gm_l72;
                                                    uint8_t t886 = GM_LD(uint8_t, (((uint8_t *)&t885) + 0));
                                                    uint8_t t887 = (uint8_t)((t886 == ((uint8_t)0ULL)));
                                                    gm_t9qkh0rsooc8d t888;
                                                    GM_ST(uint8_t, ((uint8_t *)&t888 + 0), ((uint8_t)0ULL));
                                                    if (t887) {
                                                        gm_b16_8 t889 = gm_l82;
                                                        gm_tpmdr2hmdhsqr t890;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t890 + 0), t889);
                                                        gm_l84 = t890;
                                                        void * t891 = gm_l0;
                                                        gm_tl874t2atnlh3 t892 = gm_l1;
                                                        gm_t8588ma2cr9d7 t893 = gm_l78;
                                                        gm_t88rcucg1b7uk t894 = gm_l75;
                                                        gm_t88rcucg1b7uk t895 = gm_l74;
                                                        gm_t88rcucg1b7uk t896 = gm_l74;
                                                        void * t897 = (void *)((uint8_t *)&gm_l84);
                                                        uint64_t t898 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                        gm_b16_8 t899;
                                                        GM_ST(void *, (uint8_t *)&t899, (void *)(((uint8_t *)t897 + (uintptr_t)((uint64_t)0ULL) * 16)));
                                                        GM_ST(uintptr_t, (uint8_t *)&t899 + 8, (uintptr_t)(t898));
                                                        gm_b16_8 t900 = gm_l83;
                                                        gm_f_apply_builtin_41dffti((void *)&gm_l124, (void *)NULL, cx, NULL, t891, t892, t893, t894, t895, t896, t899, t900);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        uint8_t t901 = (uint8_t)!((((uint8_t *)&gm_l124))[0] != 0);
                                                        if (t901) {
                                                        } else {
                                                            gm_t76123gfet73g t902 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l124) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t902);
                                                            goto gm_fdone;
                                                        }
                                                    } else {
                                                        void * t903 = gm_l0;
                                                        gm_tl874t2atnlh3 t904 = gm_l1;
                                                        gm_t8588ma2cr9d7 t905 = gm_l78;
                                                        gm_t88rcucg1b7uk t906 = gm_l74;
                                                        gm_t88rcucg1b7uk t907 = gm_l75;
                                                        gm_b16_8 t908 = gm_l82;
                                                        gm_b16_8 t909 = GM_LD(gm_b16_8, ((uint8_t *)&t908));
                                                        gm_b16_8 t910 = gm_l83;
                                                        gm_f_convert_is6an2k((void *)&gm_l125, (void *)NULL, cx, NULL, t903, t904, t905, t906, t907, t909, t910);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        uint8_t t911 = (uint8_t)!((((uint8_t *)&gm_l125))[0] != 0);
                                                        if (t911) {
                                                        } else {
                                                            gm_t76123gfet73g t912 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l125) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t912);
                                                            goto gm_fdone;
                                                        }
                                                    }
                                                    goto gm_lb112;
                                                }
gm_lb113:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 120, 13);
                                            }
gm_lb112:;
                                        }
gm_lb111:;
                                        uint64_t t913 = gm_l80;
                                        uint64_t r914; bool o915 = __builtin_add_overflow(t913, ((uint64_t)1ULL), &r914);
                                        uint64_t t916 = r914;
                                        gm_l80 = t916;
                                    }
                                }
gm_lb109:;
                                {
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
                            }
gm_lb108:;
                            {
                                void * t917 = gm_l0;
                                gm_tl874t2atnlh3 t918 = gm_l1;
                                gm_b16_8 t919;
                                GM_ST(void *, (uint8_t *)&t919, (void *)(gm_so6lu2e8ofi9v));
                                GM_ST(uintptr_t, (uint8_t *)&t919 + 8, (uintptr_t)(68));
                                gm_t76123gfet73g t920;
                                gm_f_trap_qh84l9d((void *)&t920, (void *)NULL, cx, NULL, t917, t918, t919);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t920);
                                goto gm_fdone;
                            }
                            gm_tcfa6l7reoosn t921 = GM_ZERO(gm_tcfa6l7reoosn);
                            memmove(gm_out, ((uint8_t *)&t921), 32);
                            goto gm_fdone;
                        }
gm_lb107:;
                    }
gm_lb106:;
                    {
                        void * t922 = gm_l0;
                        gm_tl874t2atnlh3 t923 = gm_l1;
                        gm_b16_8 t924;
                        GM_ST(void *, (uint8_t *)&t924, (void *)(gm_scqqkvgm1j3cs));
                        GM_ST(uintptr_t, (uint8_t *)&t924 + 8, (uintptr_t)(64));
                        gm_t76123gfet73g t925;
                        gm_f_trap_qh84l9d((void *)&t925, (void *)NULL, cx, NULL, t922, t923, t924);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t925);
                        goto gm_fdone;
                    }
                    gm_tcfa6l7reoosn t926 = GM_ZERO(gm_tcfa6l7reoosn);
                    memmove(gm_out, ((uint8_t *)&t926), 32);
                    goto gm_fdone;
                }
gm_lb105:;
            }
gm_lb104:;
        }
        {
            {
                uint8_t t927 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t928 = (uint8_t)(t927 == ((uint8_t)60ULL));
                if (!t928) {
                    goto gm_lb114;
                }
                uint8_t t929 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 4));
                gm_l85 = t929;
                {
                    {
                        {
                            void * t930 = gm_l0;
                            gm_t88rcucg1b7uk t931 = gm_l4;
                            gm_f_kind_htv6093((void *)&gm_l126, t930, GM_CONV(gm_csguankko4lmhd, t931));
                        }
                        uint8_t t932 = GM_LD(uint8_t, (((uint8_t *)&gm_l126) + 0));
                        uint8_t t933 = (uint8_t)(t932 == ((uint8_t)11ULL));
                        if (!t933) {
                            goto gm_lb116;
                        }
                        uint64_t t934 = GM_LD(uint64_t, (((uint8_t *)&gm_l126) + 8));
                        gm_l86 = t934;
                        gm_t88rcucg1b7uk t935 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l126) + 8) + 8));
                        gm_l87 = t935;
                        void * t936 = gm_l0;
                        gm_t88rcucg1b7uk t937 = gm_l87;
                        uint64_t t938 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t936, t937);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t939 = gm_f_us_cuv01fp(t938);
                        gm_l88 = t939;
                        uint8_t t940 = gm_l85;
                        uint64_t t941 = (uint64_t)t940;
                        uint64_t t942 = gm_f_us_cuv01fp(t941);
                        gm_l89 = t942;
                        uint64_t t943 = gm_l89;
                        gm_l91 = t943;
                        uint64_t t944 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        gm_l90 = t944;
                        {
                            for (;;) {
                                uint64_t t945 = gm_l91;
                                uint64_t t946 = gm_l90;
                                uint8_t t947 = (t945 < t946);
                                if (!t947) {
                                    goto gm_lb117;
                                }
                                {
                                    {
                                        {
                                            uint64_t t948 = gm_l91;
                                            gm_l92 = t948;
                                            void * t949 = gm_l0;
                                            void * t950 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                            uint64_t t951 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                            uint64_t t952 = gm_l92;
                                            gm_b16_8 t953 = GM_LD(gm_b16_8, (((uint8_t *)t950) + (uintptr_t)t952 * 16));
                                            gm_b16_8 t954 = GM_LD(gm_b16_8, ((uint8_t *)&t953));
                                            uint64_t t955 = gm_f_get_u64_tgpb2vh(t949, t954);
                                            uint64_t t956 = gm_f_us_cuv01fp(t955);
                                            gm_l93 = t956;
                                            uint64_t t957 = gm_l93;
                                            uint64_t t958 = gm_l89;
                                            uint64_t t959 = gm_l86;
                                            uint64_t t960 = gm_f_us_cuv01fp(t959);
                                            uint64_t r961; bool o962 = __builtin_mul_overflow(t958, t960, &r961);
                                            if (o962) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 137, 25);
                                            uint64_t t963 = r961;
                                            uint8_t t964 = (t957 >= t963);
                                            if (t964) {
                                                void * t965 = gm_l0;
                                                gm_tl874t2atnlh3 t966 = gm_l1;
                                                gm_b16_8 t967;
                                                GM_ST(void *, (uint8_t *)&t967, (void *)(gm_ssvci9220kuoj));
                                                GM_ST(uintptr_t, (uint8_t *)&t967 + 8, (uintptr_t)(44));
                                                gm_t76123gfet73g t968;
                                                gm_f_trap_qh84l9d((void *)&t968, (void *)NULL, cx, NULL, t965, t966, t967);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t968);
                                                goto gm_fdone;
                                            }
                                            void * t969 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                            uint64_t t970 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                            uint64_t t971 = gm_l93;
                                            uint64_t t972 = gm_l86;
                                            uint64_t t973 = gm_f_us_cuv01fp(t972);
                                            if (t973 == 0) gm_trap("division by zero", gm_srcns60k96jj1mt, 138, 26);
                                            uint64_t t974 = (uint64_t)(t971 / t973);
                                            if ((uintptr_t)t974 >= (uintptr_t)(t970)) gm_trap_index((uintptr_t)t974, t970, gm_srcns60k96jj1mt, 138, 24);
                                            gm_b16_8 t975 = GM_LD(gm_b16_8, (((uint8_t *)t969) + (uintptr_t)t974 * 16));
                                            gm_l94 = t975;
                                            uint64_t t976 = gm_l93;
                                            uint64_t t977 = gm_l86;
                                            uint64_t t978 = gm_f_us_cuv01fp(t977);
                                            if (t978 == 0) gm_trap("division by zero", gm_srcns60k96jj1mt, 139, 22);
                                            uint64_t t979 = (uint64_t)(t976 % t978);
                                            gm_l95 = t979;
                                            void * t980 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                            uint64_t t981 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                            uint64_t t982 = gm_l92;
                                            uint64_t t983 = gm_l89;
                                            uint64_t r984; bool o985 = __builtin_sub_overflow(t982, t983, &r984);
                                            if (o985) gm_trap("integer overflow in `-`", gm_srcns60k96jj1mt, 140, 22);
                                            uint64_t t986 = r984;
                                            uint64_t t987 = gm_l88;
                                            uint64_t r988; bool o989 = __builtin_mul_overflow(t986, t987, &r988);
                                            if (o989) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 140, 21);
                                            uint64_t t990 = r988;
                                            uint64_t t991 = gm_l92;
                                            uint64_t t992 = gm_l89;
                                            uint64_t r993; bool o994 = __builtin_sub_overflow(t991, t992, &r993);
                                            if (o994) gm_trap("integer overflow in `-`", gm_srcns60k96jj1mt, 140, 38);
                                            uint64_t t995 = r993;
                                            uint64_t r996; bool o997 = __builtin_add_overflow(t995, ((uint64_t)1ULL), &r996);
                                            if (o997) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 140, 38);
                                            uint64_t t998 = r996;
                                            uint64_t t999 = gm_l88;
                                            uint64_t r1000; bool o1001 = __builtin_mul_overflow(t998, t999, &r1000);
                                            if (o1001) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 140, 37);
                                            uint64_t t1002 = r1000;
                                            uint64_t t1003 = (uintptr_t)t990;
                                            uint64_t t1004 = (uintptr_t)t1002;
                                            if (t1003 > t1004 || t1004 > (uintptr_t)t981) gm_trap_slice(t1003, t1004, t981, gm_srcns60k96jj1mt, 140, 17);
                                            uint64_t t1005 = ((uintptr_t)t1002) - (uintptr_t)t990;
                                            gm_b16_8 t1006;
                                            GM_ST(void *, (uint8_t *)&t1006, (void *)(((uint8_t *)t980 + (uintptr_t)t990 * 1)));
                                            GM_ST(uintptr_t, (uint8_t *)&t1006 + 8, (uintptr_t)(t1005));
                                            void * t1007 = GM_LD(void *, ((uint8_t *)&gm_l94));
                                            uint64_t t1008 = GM_LD(uint64_t, (((uint8_t *)&gm_l94) + 8));
                                            uint64_t t1009 = gm_l95;
                                            uint64_t t1010 = gm_l88;
                                            uint64_t r1011; bool o1012 = __builtin_mul_overflow(t1009, t1010, &r1011);
                                            if (o1012) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 140, 71);
                                            uint64_t t1013 = r1011;
                                            uint64_t t1014 = gm_l95;
                                            uint64_t r1015; bool o1016 = __builtin_add_overflow(t1014, ((uint64_t)1ULL), &r1015);
                                            if (o1016) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 140, 80);
                                            uint64_t t1017 = r1015;
                                            uint64_t t1018 = gm_l88;
                                            uint64_t r1019; bool o1020 = __builtin_mul_overflow(t1017, t1018, &r1019);
                                            if (o1020) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 140, 79);
                                            uint64_t t1021 = r1019;
                                            uint64_t t1022 = (uintptr_t)t1013;
                                            uint64_t t1023 = (uintptr_t)t1021;
                                            if (t1022 > t1023 || t1023 > (uintptr_t)t1008) gm_trap_slice(t1022, t1023, t1008, gm_srcns60k96jj1mt, 140, 67);
                                            uint64_t t1024 = ((uintptr_t)t1021) - (uintptr_t)t1013;
                                            gm_b16_8 t1025;
                                            GM_ST(void *, (uint8_t *)&t1025, (void *)(((uint8_t *)t1007 + (uintptr_t)t1013 * 1)));
                                            GM_ST(uintptr_t, (uint8_t *)&t1025 + 8, (uintptr_t)(t1024));
                                            gm_b16_8 t1026 = GM_LD(gm_b16_8, ((uint8_t *)&t1025));
                                            gm_f_copy_from_f7j6p05(t1006, t1026);
                                            goto gm_lb120;
                                        }
gm_lb121:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 135, 13);
                                    }
gm_lb120:;
                                }
gm_lb119:;
                                uint64_t t1027 = gm_l91;
                                uint64_t r1028; bool o1029 = __builtin_add_overflow(t1027, ((uint64_t)1ULL), &r1028);
                                uint64_t t1030 = r1028;
                                gm_l91 = t1030;
                            }
                        }
gm_lb117:;
                        {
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
                    }
gm_lb116:;
                    {
                        void * t1031 = gm_l0;
                        gm_tl874t2atnlh3 t1032 = gm_l1;
                        gm_b16_8 t1033;
                        GM_ST(void *, (uint8_t *)&t1033, (void *)(gm_s1tv0n9hk7497));
                        GM_ST(uintptr_t, (uint8_t *)&t1033 + 8, (uintptr_t)(57));
                        gm_t76123gfet73g t1034;
                        gm_f_trap_qh84l9d((void *)&t1034, (void *)NULL, cx, NULL, t1031, t1032, t1033);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t1034);
                        goto gm_fdone;
                    }
                    gm_tcfa6l7reoosn t1035 = GM_ZERO(gm_tcfa6l7reoosn);
                    memmove(gm_out, ((uint8_t *)&t1035), 32);
                    goto gm_fdone;
                }
gm_lb115:;
            }
gm_lb114:;
        }
        {
            {
                uint8_t t1036 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                uint8_t t1037 = (uint8_t)(t1036 == ((uint8_t)61ULL));
                if (!t1037) {
                    goto gm_lb122;
                }
                gm_l97 = ((uint64_t)0ULL);
                uint64_t t1038 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                gm_l96 = t1038;
                {
                    for (;;) {
                        uint64_t t1039 = gm_l97;
                        uint64_t t1040 = gm_l96;
                        uint8_t t1041 = (t1039 < t1040);
                        if (!t1041) {
                            goto gm_lb123;
                        }
                        {
                            {
                                {
                                    uint64_t t1042 = gm_l97;
                                    gm_l98 = t1042;
                                    void * t1043 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                    uint64_t t1044 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1044)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1044, gm_srcns60k96jj1mt, 145, 25);
                                    void * t1045 = GM_LD(void *, (((uint8_t *)t1043) + (uintptr_t)((uint64_t)1ULL) * 16));
                                    uint64_t t1046 = GM_LD(uint64_t, ((((uint8_t *)t1043) + (uintptr_t)((uint64_t)1ULL) * 16) + 8));
                                    uint64_t t1047 = gm_l98;
                                    if ((uintptr_t)t1047 >= (uintptr_t)(t1046)) gm_trap_index((uintptr_t)t1047, t1046, gm_srcns60k96jj1mt, 145, 25);
                                    uint8_t t1048 = GM_LD(uint8_t, (((uint8_t *)t1045) + (uintptr_t)t1047 * 1));
                                    uint64_t t1049 = (uint64_t)t1048;
                                    uint64_t t1050 = gm_f_us_cuv01fp(t1049);
                                    gm_l99 = t1050;
                                    void * t1051 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                    uint64_t t1052 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                    uint64_t t1053 = gm_l98;
                                    uint64_t t1054 = gm_l99;
                                    uint64_t t1055 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                    uint8_t t1056 = (t1054 < t1055);
                                    if (t1056) {
                                        void * t1057 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                        uint64_t t1058 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t1058)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t1058, gm_srcns60k96jj1mt, 146, 43);
                                        void * t1059 = GM_LD(void *, (((uint8_t *)t1057) + (uintptr_t)((uint64_t)0ULL) * 16));
                                        uint64_t t1060 = GM_LD(uint64_t, ((((uint8_t *)t1057) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                        uint64_t t1061 = gm_l99;
                                        if ((uintptr_t)t1061 >= (uintptr_t)(t1060)) gm_trap_index((uintptr_t)t1061, t1060, gm_srcns60k96jj1mt, 146, 43);
                                        uint8_t t1062 = GM_LD(uint8_t, (((uint8_t *)t1059) + (uintptr_t)t1061 * 1));
                                        gm_l127 = t1062;
                                    } else {
                                        gm_l127 = ((uint8_t)0ULL);
                                    }
                                    uint8_t t1063 = gm_l127;
                                    GM_ST(uint8_t, (((uint8_t *)t1051) + (uintptr_t)t1053 * 1), t1063);
                                    goto gm_lb126;
                                }
gm_lb127:;
                                gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 144, 13);
                            }
gm_lb126:;
                        }
gm_lb125:;
                        uint64_t t1064 = gm_l97;
                        uint64_t r1065; bool o1066 = __builtin_add_overflow(t1064, ((uint64_t)1ULL), &r1065);
                        uint64_t t1067 = r1065;
                        gm_l97 = t1067;
                    }
                }
gm_lb123:;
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
gm_lb122:;
            {
                void * t1068 = gm_l0;
                gm_tl874t2atnlh3 t1069 = gm_l1;
                gm_b16_8 t1070;
                GM_ST(void *, (uint8_t *)&t1070, (void *)(gm_s5e5797b1jurs));
                GM_ST(uintptr_t, (uint8_t *)&t1070 + 8, (uintptr_t)(19));
                gm_t76123gfet73g t1071;
                gm_f_unsupported_70vvk1e((void *)&t1071, (void *)NULL, cx, NULL, t1068, t1069, t1070);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t1071);
                goto gm_fdone;
            }
gm_lb128:;
            gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 7, 5);
        }
    }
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
