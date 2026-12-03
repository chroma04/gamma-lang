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

/* ---- heap (behind the core library's @heap_alloc / @heap_free) ------------------ */

/* Returns NULL when out of memory. In debug builds (gm_debug != 0) the block is filled with
 * 0xAA, and gm_heap_free traps on double and invalid frees (it keeps track of live blocks). */
GM_API void *gm_heap_alloc(size_t size, size_t align);
GM_API void gm_heap_free(void *p, size_t size, size_t align, const char *file, uint32_t line, uint32_t col);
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
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { void * a[2]; } gm_t5fru0lp11n7t;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; void * f2; } gm_ta612fil812pm;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { void * a[1]; } gm_tn3r4rvlh0rsv;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
typedef struct { gm_t88rcucg1b7uk f0; gm_tl874t2atnlh3 f1; } gm_t2i8ne5ibd7v4;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
_Static_assert(sizeof(gm_t5fru0lp11n7t) == 16 && _Alignof(gm_t5fru0lp11n7t) == 8 && offsetof(gm_t5fru0lp11n7t, a) == 0, "layout of `[2]?^Expr`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; } f1; } gm_t8588ma2cr9d7;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { gm_tmn7n0n9raou5 f0; void * f1; } gm_t8jsc4n9vp2ib;
typedef struct { gm_t2lqu8jsj511d a[3]; } gm_t8o2b5qnbhu2s;
typedef struct { gm_t88rcucg1b7uk f0; gm_tl874t2atnlh3 f1; gm_b16_8 f2; uint8_t f3; uint8_t f4; uint8_t pe[6]; } gm_t91vm1g0k2rpm;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta612fil812pm) == 24 && _Alignof(gm_ta612fil812pm) == 8 && offsetof(gm_ta612fil812pm, f0) == 0 && offsetof(gm_ta612fil812pm, f1) == 8 && offsetof(gm_ta612fil812pm, f2) == 16, "layout of `(is_and: bool, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t f1; } gm_taari1s0m51a7;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t9qkh0rsooc8d v0; gm_b16_8 v1; } f1; } gm_tabb710d9mq2e;
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; } f1; } gm_tftb1odc739t5;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; } gm_thsh8t5u55gps;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { gm_b16_8 a[27]; } gm_tlg1vmfbpbvtq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
_Static_assert(sizeof(gm_tn3r4rvlh0rsv) == 8 && _Alignof(gm_tn3r4rvlh0rsv) == 8 && offsetof(gm_tn3r4rvlh0rsv, a) == 0, "layout of `[1]^Expr`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; } gm_tud7oovfvnf43;
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `([]u8, string, string, string)`");
_Static_assert(sizeof(gm_t2i8ne5ibd7v4) == 16 && _Alignof(gm_t2i8ne5ibd7v4) == 4 && offsetof(gm_t2i8ne5ibd7v4, f0) == 0 && offsetof(gm_t2i8ne5ibd7v4, f1) == 4, "layout of `(ty: Ty, span: Span)`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
typedef struct { gm_ts6oqppjh0ba3 f0; gm_ts6oqppjh0ba3 f1; gm_ts6oqppjh0ba3 f2; gm_ts6oqppjh0ba3 f3; } gm_t6htphat2tk14;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t8588ma2cr9d7) == 12 && _Alignof(gm_t8588ma2cr9d7) == 4 && offsetof(gm_t8588ma2cr9d7, f0) == 0 && offsetof(gm_t8588ma2cr9d7, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_t8o2b5qnbhu2s) == 48 && _Alignof(gm_t8o2b5qnbhu2s) == 8 && offsetof(gm_t8o2b5qnbhu2s, a) == 0, "layout of `[3](u64, u64)`");
_Static_assert(sizeof(gm_t91vm1g0k2rpm) == 40 && _Alignof(gm_t91vm1g0k2rpm) == 8 && offsetof(gm_t91vm1g0k2rpm, f0) == 0 && offsetof(gm_t91vm1g0k2rpm, f1) == 4 && offsetof(gm_t91vm1g0k2rpm, f2) == 16 && offsetof(gm_t91vm1g0k2rpm, f3) == 32 && offsetof(gm_t91vm1g0k2rpm, f4) == 33, "layout of `NumericObligation`");
typedef struct { gm_t8588ma2cr9d7 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_t9q8lhljes74c;
_Static_assert(sizeof(gm_taari1s0m51a7) == 2 && _Alignof(gm_taari1s0m51a7) == 1 && offsetof(gm_taari1s0m51a7, f0) == 0 && offsetof(gm_taari1s0m51a7, f1) == 1, "layout of `?UnOp`");
_Static_assert(sizeof(gm_tabb710d9mq2e) == 24 && _Alignof(gm_tabb710d9mq2e) == 8 && offsetof(gm_tabb710d9mq2e, f0) == 0 && offsetof(gm_tabb710d9mq2e, f1) == 8, "layout of `AllocError![]u8`");
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
typedef struct { gm_tlcm4lvu3g1a8 f0; uint8_t f1; uint8_t pe[7]; } gm_tb7u19loo3j87;
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tftb1odc739t5) == 2 && _Alignof(gm_tftb1odc739t5) == 1 && offsetof(gm_tftb1odc739t5, f0) == 0 && offsetof(gm_tftb1odc739t5, f1) == 1, "layout of `AllocError!()`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thsh8t5u55gps) == 20 && _Alignof(gm_thsh8t5u55gps) == 4 && offsetof(gm_thsh8t5u55gps, f0) == 0 && offsetof(gm_thsh8t5u55gps, f1) == 4 && offsetof(gm_thsh8t5u55gps, f2) == 8, "layout of `(from: Ty, to: Ty, span: Span)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(i: usize, x: Ty)`");
_Static_assert(sizeof(gm_tlg1vmfbpbvtq) == 432 && _Alignof(gm_tlg1vmfbpbvtq) == 8 && offsetof(gm_tlg1vmfbpbvtq, a) == 0, "layout of `[27]string`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t2i8ne5ibd7v4 v0; gm_thsh8t5u55gps v1; gm_t2i8ne5ibd7v4 v2; gm_t91vm1g0k2rpm v3; } f1; } gm_tpm220j5qhjke;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tud7oovfvnf43) == 80 && _Alignof(gm_tud7oovfvnf43) == 8 && offsetof(gm_tud7oovfvnf43, f0) == 0 && offsetof(gm_tud7oovfvnf43, f1) == 16 && offsetof(gm_tud7oovfvnf43, f2) == 32 && offsetof(gm_tud7oovfvnf43, f3) == 48 && offsetof(gm_tud7oovfvnf43, f4) == 64, "layout of `(string, string, string, string, string)`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; uint32_t v17; gm_tnpifv20irnph v18; uint32_t v19; } f1; } gm_t53at80pfdus3;
_Static_assert(sizeof(gm_t6htphat2tk14) == 8 && _Alignof(gm_t6htphat2tk14) == 1 && offsetof(gm_t6htphat2tk14, f0) == 0 && offsetof(gm_t6htphat2tk14, f1) == 2 && offsetof(gm_t6htphat2tk14, f2) == 4 && offsetof(gm_t6htphat2tk14, f3) == 6, "layout of `(BinOp, BinOp, BinOp, BinOp)`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t9q8lhljes74c) == 32 && _Alignof(gm_t9q8lhljes74c) == 8 && offsetof(gm_t9q8lhljes74c, f0) == 0 && offsetof(gm_t9q8lhljes74c, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tb7u19loo3j87) == 24 && _Alignof(gm_tb7u19loo3j87) == 8 && offsetof(gm_tb7u19loo3j87, f0) == 0 && offsetof(gm_tb7u19loo3j87, f1) == 16, "layout of `?(len: u64, elem: Ty)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tpm220j5qhjke) == 48 && _Alignof(gm_tpm220j5qhjke) == 8 && offsetof(gm_tpm220j5qhjke, f0) == 0 && offsetof(gm_tpm220j5qhjke, f1) == 8, "layout of `Obligation`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_t53at80pfdus3) == 56 && _Alignof(gm_t53at80pfdus3) == 8 && offsetof(gm_t53at80pfdus3, f0) == 0 && offsetof(gm_t53at80pfdus3, f1) == 8, "layout of `TyKind`");
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tkn42u7na3t81 v8; gm_t88rcucg1b7uk v9; gm_t3rcjibl8kkg4 v10; gm_t08olq97rscn3 v11; uint32_t v12; gm_tcc1rq4n1avb2 v13; gm_t3877pk7lv748 v14; void * v15; gm_tbl8il92l97ut v16; gm_tlcl4u558l6p5 v17; gm_tao63pk3r18v5 v18; void * v19; void * v20; void * v21; void * v22; uint32_t v23; uint32_t v24; uint32_t v25; gm_t8ghgl2jj0qha v26; gm_trl9d7m1k5lbd v27; gm_ta612fil812pm v28; gm_t8jsc4n9vp2ib v29; gm_t9q8lhljes74c v30; gm_to76jli3bqddq v31; gm_b16_8 v32; gm_b16_8 v33; void * v34; gm_ttggq7ng4kp3p v35; void * v36; gm_tsplfr33dsvji v37; gm_t3dcoc7077t1q v38; gm_t083kd7b1kkag v39; gm_tlcl4u558l6p5 v40; gm_tkaapcii86udk v41; gm_tlcl4u558l6p5 v42; void * v43; gm_trl2khmuphncd v44; gm_t710lsrq1m8gk v45; gm_teo9d4mncjfdu v46; gm_te9hrk0u35rev v47; gm_ttggq7ng4kp3p v48; void * v49; gm_t3mf58gv9kf3n v50; void * v51; void * v52; void * v53; void * v54; gm_tandvbt63uk7n v55; gm_t710lsrq1m8gk v56; } f1; } gm_tmun1frmr8p8u;
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tmun1frmr8p8u f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_th7vjdre624ls;
_Static_assert(sizeof(gm_tmun1frmr8p8u) == 64 && _Alignof(gm_tmun1frmr8p8u) == 8 && offsetof(gm_tmun1frmr8p8u, f0) == 0 && offsetof(gm_tmun1frmr8p8u, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_th7vjdre624ls) == 88 && _Alignof(gm_th7vjdre624ls) == 8 && offsetof(gm_th7vjdre624ls, f0) == 0 && offsetof(gm_th7vjdre624ls, f1) == 8 && offsetof(gm_th7vjdre624ls, f2) == 72, "layout of `Expr`");
struct gm_fr_compound_number_binary_p7eerjs {
    gm_frame h;
    gm_trqfvmjtt4sij l24; /* stmts */
    gm_trqfvmjtt4sij l27; /* elems */
    void * ret;
};
struct gm_fr_compound_number_elem_6d1d2ni {
    gm_frame h;
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_compound_number_unary_4h478fs {
    gm_frame h;
    gm_trqfvmjtt4sij l11; /* stmts */
    gm_trqfvmjtt4sij l13; /* elems */
    void * ret;
};
struct gm_fr_describe_operand_509et87 {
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
struct gm_fr_empty_slice_qm5tp1g {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vj3ckdj_2 {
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
struct gm_fr_format_1oelod5 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_6up4rm5 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_86pfrlj {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_9rhpk5t {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_c8fgv1v {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_d0lfl1k {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_davqh84 {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_gmfdekn {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_h4jcodi {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_iepqo20 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_jn4ifp1 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_ko5t8rr {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_mcgdakk {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_mrlevsk {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_p0j9lf7 {
    gm_frame h;
    gm_tud7oovfvnf43 l0; /* args */
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_pdashts {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_vq3bur7 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_is_compound_number_kbipjl5 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_float_3jk89qu {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_math_vector_09mtuao {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_t53at80pfdus3 ret;
};
struct gm_fr_list_ir0h3tc_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vp1djv1_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_math_elem_iuerhch {
    gm_frame h;
    void * ret;
};
struct gm_fr_math_vector_conversion_0cttjm0 {
    gm_frame h;
    gm_trqfvmjtt4sij l12; /* stmts */
    gm_trqfvmjtt4sij l14; /* elems */
    void * ret;
};
struct gm_fr_math_vector_method_ko2814s {
    gm_frame h;
    gm_trqfvmjtt4sij l10; /* stmts */
    gm_trqfvmjtt4sij l24; /* elems */
    gm_t8o2b5qnbhu2s l25; /* <tmp> */
    gm_trqfvmjtt4sij l34; /* elems */
    gm_trqfvmjtt4sij l39; /* elems */
    void * ret;
};
struct gm_fr_plain_ammlio2 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_7koe9lk {
    gm_frame h;
    gm_tpm220j5qhjke l1; /* x */
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_d943vgp_2 {
    gm_frame h;
    gm_th7vjdre624ls l1; /* x */
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_61fb705_2 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_emnjbt3 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_report_eardf07 {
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
struct gm_fr_usize_ty_qnrd30f {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbqb4gb1d92(const uint8_t *a, const uint8_t *b);
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) void * gm_f_arith_op_hsstk43(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) uint8_t gm_f_arity_vmamjfj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_bind_temp_sa5rcbr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_binop_text_0ljfc0r(gm_ts6oqppjh0ba3 a0);
__attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_builtin_a7cjd7d(void *env, gm_node *cx, gm_node *inst, gm_t8588ma2cr9d7 a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_compound_number_binary_p7eerjs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_compound_number_elem_6d1d2ni(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_compound_number_unary_4h478fs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_describe_operand_509et87(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qm5tp1g(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_format_1oelod5(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_format_65ee4ra(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_format_6up4rm5(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_86pfrlj(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_9rhpk5t(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_format_9u9ohk5(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_format_c8fgv1v(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_d0lfl1k(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_davqh84(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_format_fdoda7b(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_format_fjqj2pj(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_format_gmfdekn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_h4jcodi(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_iepqo20(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_jn4ifp1(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_ko5t8rr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_mcgdakk(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_mrlevsk(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_p0j9lf7(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_pdashts(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) void gm_f_format_roumpdn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_format_rqlkk21(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_format_vq3bur7(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_compound_number_kbipjl5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_float_3jk89qu(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_math_vector_09mtuao(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_signed_integer_s66djm7(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint8_t gm_f_lossless_a54o69s(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) void * gm_f_math_elem_iuerhch(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint64_t a3);
__attribute__((aligned(4))) void * gm_f_math_vector_conversion_0cttjm0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_math_vector_method_ko2814s(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void gm_f_math_vector_parts_49c7865(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) uint8_t gm_f_plain_ammlio2(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_7koe9lk(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_d943vgp_2(void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_push_o4ckdr1(void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_61fb705_2(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_emnjbt3(void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_raw_4ag1s1i(void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_require_unsigned_0fhlknt(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unify_operands_5sp7j1j(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_unify_t2qjv2p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_value_arg_i5l23i1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_var_kind_1sl5sig(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
extern uint8_t gm_cukabrstocl[432] __attribute__((aligned(8)));
extern const uint8_t gm_s06nnq6fe98bg[53];
extern const uint8_t gm_s25euhn4i5qkh[72];
extern const uint8_t gm_s2mtoab140jp6[4];
extern const uint8_t gm_s3vn3760p6488[103];
extern const uint8_t gm_s40upcq09aufa[39];
extern const uint8_t gm_s4pmpk07ugvq6[5];
extern const uint8_t gm_s6fdn1h3c830p[5];
extern const uint8_t gm_s6tn8kl12f5ru[27];
extern const uint8_t gm_s7lb197di7d72[37];
extern const uint8_t gm_s9lh30p1g8vti[54];
extern const uint8_t gm_sa831sfid0hf3[2];
extern const uint8_t gm_sbb1ri5er9djq[4];
extern const uint8_t gm_sbl3pbs9195ho[4];
extern const uint8_t gm_sdinre9qvo2vq[28];
extern const uint8_t gm_se62v1mjbig2r[21];
extern const uint8_t gm_sejjhtlr11ojd[60];
extern const uint8_t gm_sf372rql24e3n[17];
extern const uint8_t gm_sffcmqsfdatal[47];
extern const uint8_t gm_sg1h22ve4uqmq[4];
extern const uint8_t gm_sgc02r26g8j6o[57];
extern const uint8_t gm_sgvnpogt67see[6];
extern const uint8_t gm_sjsojd1o1489e[34];
extern const uint8_t gm_skolmnfc0ccbd[2];
extern const uint8_t gm_sla6dgu7p35mv[31];
extern const uint8_t gm_sm3o0uerjumpm[4];
extern const uint8_t gm_snivf25e5fme8[6];
extern const uint8_t gm_sp66nadh171v3[19];
extern const uint8_t gm_sptjupp93c9n4[56];
extern const uint8_t gm_sqa5rf17c57e4[5];
extern const uint8_t gm_sqhh38dkd5qvg[43];
extern const uint8_t gm_sr486u97qk9sk[13];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src2ah81i3aa8hm[];
extern const char gm_srci09ctgf0djoe[];
extern const char gm_srck5orfpjti60c[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_ssnn9u3skptri[75];
extern const uint8_t gm_stoidbi3vfa99[30];
extern const gm_tmpl gm_tpl1okik3clcoee;
extern const gm_tmpl gm_tpl1qq6rf1tb5ds;
extern const gm_tmpl gm_tpl2lqr5lnbpsvm;
extern const gm_tmpl gm_tpl4phv0vr9as7f;
extern const gm_tmpl gm_tpl98as72l6ukas;
extern const gm_tmpl gm_tplb86aokjj8d2b;
extern const gm_tmpl gm_tplbo3vrh9egnst;
extern const gm_tmpl gm_tplff85tslj1ph5;
extern const gm_tmpl gm_tplftg0h8omro11;
extern const gm_tmpl gm_tplfv85d3oogq60;
extern const gm_tmpl gm_tplgj9d3igk4i62;
extern const gm_tmpl gm_tpljcgfng3gohsk;
extern const gm_tmpl gm_tplo08f1kg3k97n;
extern const gm_tmpl gm_tplovio05rtno6h;
extern const gm_tmpl gm_tplq2jm9n7vekeo;
extern const gm_tmpl gm_tplsbqgr9k4itq0;
extern const gm_tmpl gm_tplurkkmrij8g4f;
extern const gm_type gm_tyo86ks9qkvt;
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
inline bool gm_eqbqb4gb1d92(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)0) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)1) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)2) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)3) return gm_eqehhdtpeti1(a + 1, b + 1);
    return true;
}
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_compound_number_elem_6d1d2ni(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_compound_number_elem_6d1d2ni F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tlcm4lvu3g1a8 gm_l2; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 133u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tb7u19loo3j87 gm_l3;
    {
        {
            void * t4 = gm_l0;
            void * t5 = GM_LD(void *, ((uint8_t *)t4));
            void * t6 = (void *)(((uint8_t *)t5) + 8);
            gm_t88rcucg1b7uk t7 = gm_l1;
            gm_f_math_vector_parts_49c7865((void *)&gm_l3, t6, GM_CONV(gm_csguankko4lmhd, t7));
            uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            gm_tlcm4lvu3g1a8 t9 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l3));
            gm_l2 = t9;
            gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l2) + 8));
            gm_tkn42u7na3t81 t11;
            GM_ST(uint8_t, (uint8_t *)&t11 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t11 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t11), t10);
            ((uint8_t *)&t11)[4] = 1;
            F.ret = t11;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_tkn42u7na3t81 t12;
    memset(&t12, 0, sizeof t12);
    F.ret = t12;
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qm5tp1g(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_qm5tp1g F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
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
inline __attribute__((aligned(4))) void gm_f_format_1oelod5(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_1oelod5 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sgc02r26g8j6o));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(56));
    gm_t6j6smj7qoctu t3 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)a0));
    gm_f_format_fdoda7b((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tpljcgfng3gohsk), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_6up4rm5(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_6up4rm5 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sla6dgu7p35mv));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(30));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplftg0h8omro11), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_86pfrlj(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_86pfrlj F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9lh30p1g8vti));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(53));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tpl1qq6rf1tb5ds), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_9rhpk5t(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9rhpk5t F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdinre9qvo2vq));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(27));
    gm_t6j6smj7qoctu t3 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)a0));
    gm_f_format_fdoda7b((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tplurkkmrij8g4f), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_c8fgv1v(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_c8fgv1v F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sffcmqsfdatal));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(46));
    gm_t3877pk7lv748 t3 = GM_LD(gm_t3877pk7lv748, ((uint8_t *)a0));
    gm_f_format_fjqj2pj((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tplbo3vrh9egnst), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_d0lfl1k(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_d0lfl1k F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_stoidbi3vfa99));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(29));
    gm_tfeab279c16rr t3 = GM_LD(gm_tfeab279c16rr, ((uint8_t *)a0));
    gm_f_format_9u9ohk5((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tpl2lqr5lnbpsvm), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_davqh84(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_davqh84 F;
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s06nnq6fe98bg));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(52));
    gm_t0uuhaljsf410 t3 = GM_LD(gm_t0uuhaljsf410, ((uint8_t *)a0));
    gm_f_format_rqlkk21((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tplo08f1kg3k97n), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_gmfdekn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_gmfdekn F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sptjupp93c9n4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(55));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplq2jm9n7vekeo), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_h4jcodi(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h4jcodi F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqa5rf17c57e4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplsbqgr9k4itq0), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_iepqo20(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_iepqo20 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s3vn3760p6488));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(102));
    gm_t6j6smj7qoctu t3 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)a0));
    gm_f_format_fdoda7b((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tpl98as72l6ukas), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_jn4ifp1(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jn4ifp1 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s25euhn4i5qkh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(71));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplovio05rtno6h), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_ko5t8rr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ko5t8rr F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_se62v1mjbig2r));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplff85tslj1ph5), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_mcgdakk(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_mcgdakk F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s40upcq09aufa));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplb86aokjj8d2b), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_mrlevsk(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mrlevsk F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sqhh38dkd5qvg));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(42));
    gm_t6j6smj7qoctu t3 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)a0));
    gm_f_format_fdoda7b((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tpl4phv0vr9as7f), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_p0j9lf7(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p0j9lf7 F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s7lb197di7d72));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(36));
    gm_tud7oovfvnf43 t3 = GM_LD(gm_tud7oovfvnf43, ((uint8_t *)a0));
    gm_f_format_65ee4ra((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tpl1okik3clcoee), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_pdashts(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pdashts F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sejjhtlr11ojd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(59));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplgj9d3igk4i62), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_vq3bur7(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_vq3bur7 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6tn8kl12f5ru));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(26));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplfv85d3oogq60), t3);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_compound_number_kbipjl5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_is_compound_number_kbipjl5 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t0 */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK(&F, 87u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 96);
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_t88rcucg1b7uk t7 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t3, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t7;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    void * t10 = (void *)(((uint8_t *)t9) + 8);
    gm_t88rcucg1b7uk t11 = gm_l2;
    uint8_t t12 = gm_f_is_math_vector_09mtuao(t10, GM_CONV(gm_csguankko4lmhd, t11));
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_float_3jk89qu(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_float_3jk89qu F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 86u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l2;
    gm_t53at80pfdus3 gm_l3;
    void * t5 = gm_l0;
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&gm_l3, t5, GM_CONV(gm_csguankko4lmhd, t6));
    {
        {
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)3ULL));
            if (!t8) {
                goto gm_lb2;
            }
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srck5orfpjti60c, 10, 56);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_math_vector_09mtuao(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_math_vector_09mtuao F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 53u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l2;
    gm_tb7u19loo3j87 gm_l3;
    void * t5 = gm_l0;
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_f_math_vector_parts_49c7865((void *)&gm_l3, t5, GM_CONV(gm_csguankko4lmhd, t6));
    {
        {
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
            if (t7) {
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
        gm_trap("no match arm matched the scrutinee", gm_srck5orfpjti60c, 26, 62);
    }
gm_lb1:;
    uint8_t t8 = gm_l2;
    F.ret = t8;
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
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    uint64_t t6 = (uint64_t)t5;
    if ((uintptr_t)t6 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t6, t4, gm_src0ih77f43mhf2, 151, 54);
    memmove(gm_out, (((uint8_t *)t3) + (uintptr_t)t6 * 56), 56);
    goto gm_fdone;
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
inline __attribute__((aligned(4))) uint8_t gm_f_plain_ammlio2(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_plain_ammlio2 F;
    void * gm_l0; /* ts */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l2;
    gm_t53at80pfdus3 gm_l3;
    void * t5 = gm_l0;
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&gm_l3, t5, GM_CONV(gm_csguankko4lmhd, t6));
    {
        {
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)11ULL));
            if (!t8) {
                goto gm_lb2;
            }
            uint8_t t9 = GM_LD(uint8_t, (((((uint8_t *)&gm_l3) + 8) + 12) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)0ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 251, 53);
    }
gm_lb1:;
    uint8_t t11 = gm_l2;
    F.ret = t11;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_7koe9lk(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_7koe9lk F;
    void * gm_l0; /* l */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_tftb1odc739t5 gm_l3;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_qm5tp1g();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_emnjbt3(t8, ((uint64_t)1ULL), t10);
        gm_l3 = t11;
        uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
        if (t12) {
        } else {
            gm_t9qkh0rsooc8d t13 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 1));
            gm_tftb1odc739t5 t14;
            ((uint8_t *)&t14)[0] = 1;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t14 + 1), t13);
            F.ret = t14;
            goto gm_fret;
        }
    }
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    uint64_t t17 = gm_l2;
    memmove((((uint8_t *)t16) + (uintptr_t)t17 * 48), ((uint8_t *)&F.l1), 48);
    void * t18 = gm_l0;
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    uint64_t t21 = gm_l2;
    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
    uint64_t t24 = r22;
    uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 48)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t18), t26);
    gm_tftb1odc739t5 t27;
    GM_ST(uint8_t, (uint8_t *)&t27 + 1, 0);
    ((uint8_t *)&t27)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t27 + 1), GM_ZERO(gm_b0_1));
    F.ret = t27;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_d943vgp_2(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_d943vgp_2 F;
    void * gm_l0; /* l */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_tftb1odc739t5 gm_l3;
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
        gm_tftb1odc739t5 t11 = gm_f_regrow_61fb705_2(t8, ((uint64_t)1ULL), t10);
        gm_l3 = t11;
        uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
        if (t12) {
        } else {
            gm_t9qkh0rsooc8d t13 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 1));
            gm_tftb1odc739t5 t14;
            ((uint8_t *)&t14)[0] = 1;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t14 + 1), t13);
            F.ret = t14;
            goto gm_fret;
        }
    }
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    uint64_t t17 = gm_l2;
    memmove((((uint8_t *)t16) + (uintptr_t)t17 * 88), ((uint8_t *)&F.l1), 88);
    void * t18 = gm_l0;
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    uint64_t t21 = gm_l2;
    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
    uint64_t t24 = r22;
    uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 88)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t18), t26);
    gm_tftb1odc739t5 t27;
    GM_ST(uint8_t, (uint8_t *)&t27 + 1, 0);
    ((uint8_t *)&t27)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t27 + 1), GM_ZERO(gm_b0_1));
    F.ret = t27;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_61fb705_2(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_61fb705_2 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    gm_b16_8 gm_l2; /* tail */
    GM_STACK_CHECK(&F, 86u);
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
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)88ULL), ((uint64_t)8ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_emnjbt3(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_emnjbt3 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    gm_b16_8 gm_l2; /* tail */
    GM_STACK_CHECK(&F, 86u);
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
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)8ULL));
    F.ret = t8;
    goto gm_fret;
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
    gm_f_push_o4ckdr1(t2, &t5);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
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
__attribute__((aligned(4))) void * gm_f_compound_number_binary_p7eerjs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_compound_number_binary_p7eerjs F;
    void * gm_l0; /* cx */
    gm_ts6oqppjh0ba3 gm_l1; /* op */
    void * gm_l2; /* lhs0 */
    void * gm_l3; /* r0 */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    void * gm_l6; /* lhs */
    void * gm_l7; /* r */
    gm_b16_8 gm_l8; /* opn */
    gm_t88rcucg1b7uk gm_l9; /* lt */
    gm_t88rcucg1b7uk gm_l10; /* rt */
    uint8_t gm_l11; /* left_is_agg */
    gm_t88rcucg1b7uk gm_l12; /* agg */
    gm_t88rcucg1b7uk gm_l13; /* elem */
    gm_t88rcucg1b7uk gm_l14; /* other */
    uint8_t gm_l15; /* both */
    gm_b16_8 gm_l16; /* what */
    uint8_t gm_l17; /* shift */
    uint8_t gm_l18; /* scales */
    gm_b16_8 gm_l19; /* hint */
    gm_b16_8 gm_l20; /* l */
    gm_b16_8 gm_l21; /* rr */
    gm_b16_8 gm_l22; /* shown */
    uint64_t gm_l23; /* n */
    void * gm_l25; /* l */
    void * gm_l26; /* rv */
    uint64_t gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* i */
    void * gm_l31; /* a */
    void * gm_l32; /* b */
    void * gm_l33; /* e */
    gm_t9qkh0rsooc8d gm_l34; /* f */
    gm_ts6oqppjh0ba3 gm_l35; /* top */
    void * gm_l36; /* arr */
    GM_STACK_CHECK(&F, 3238u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l37;
    gm_tkn42u7na3t81 gm_l38;
    gm_tabb710d9mq2e gm_l39;
    gm_tabb710d9mq2e gm_l40;
    uint8_t gm_l41;
    uint8_t gm_l42;
    uint8_t gm_l43;
    gm_tabb710d9mq2e gm_l44;
    gm_tabb710d9mq2e gm_l45;
    uint8_t gm_l46;
    uint8_t gm_l47;
    uint8_t gm_l48;
    gm_tabb710d9mq2e gm_l49;
    gm_tabb710d9mq2e gm_l50;
    uint8_t gm_l51;
    gm_t9qkh0rsooc8d gm_l52;
    gm_tabb710d9mq2e gm_l53;
    gm_tb7u19loo3j87 gm_l54;
    gm_tlcm4lvu3g1a8 gm_l55;
    uint8_t gm_l56;
    gm_tftb1odc739t5 gm_l57;
    gm_tftb1odc739t5 gm_l58;
    {
        void * t33 = gm_l0;
        void * t34 = GM_LD(void *, ((uint8_t *)t33));
        void * t35 = (void *)(((uint8_t *)t34) + 8);
        gm_l5 = t35;
        void * t36 = gm_l2;
        gm_l6 = t36;
        void * t37 = gm_l3;
        gm_l7 = t37;
        gm_ts6oqppjh0ba3 t38 = gm_l1;
        gm_b16_8 t39 = gm_f_binop_text_0ljfc0r(t38);
        gm_l8 = t39;
        void * t40 = gm_l0;
        void * t41 = (void *)(((uint8_t *)t40) + 96);
        void * t42 = gm_l0;
        void * t43 = GM_LD(void *, ((uint8_t *)t42));
        void * t44 = gm_l6;
        gm_t88rcucg1b7uk t45 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t44));
        gm_t88rcucg1b7uk t46 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t41, t43, t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t46;
        void * t47 = gm_l0;
        void * t48 = (void *)(((uint8_t *)t47) + 96);
        void * t49 = gm_l0;
        void * t50 = GM_LD(void *, ((uint8_t *)t49));
        void * t51 = gm_l7;
        gm_t88rcucg1b7uk t52 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t51));
        gm_t88rcucg1b7uk t53 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t48, t50, t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t53;
        void * t54 = gm_l5;
        gm_t88rcucg1b7uk t55 = gm_l9;
        uint8_t t56 = gm_f_is_error_8k27gd1(t54, GM_CONV(gm_csguankko4lmhd, t55));
        if (t56) {
            gm_l37 = ((uint8_t)1);
        } else {
            void * t57 = gm_l5;
            gm_t88rcucg1b7uk t58 = gm_l10;
            uint8_t t59 = gm_f_is_error_8k27gd1(t57, GM_CONV(gm_csguankko4lmhd, t58));
            gm_l37 = t59;
        }
        uint8_t t60 = gm_l37;
        if (t60) {
            void * t61 = gm_l0;
            void * t62 = GM_LD(void *, ((uint8_t *)t61));
            gm_tl874t2atnlh3 t63 = gm_l4;
            void * t64 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t62, t63);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t64;
            goto gm_fret;
        }
        void * t65 = gm_l0;
        gm_t88rcucg1b7uk t66 = gm_l9;
        uint8_t t67 = gm_f_is_compound_number_kbipjl5((void *)NULL, cx, NULL, t65, t66);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t67;
        uint8_t t68 = gm_l11;
        if (t68) {
            gm_t88rcucg1b7uk t69 = gm_l9;
            gm_l12 = t69;
        } else {
            gm_t88rcucg1b7uk t70 = gm_l10;
            gm_l12 = t70;
        }
        void * t71 = gm_l0;
        gm_t88rcucg1b7uk t72 = gm_l12;
        gm_tkn42u7na3t81 t73 = gm_f_compound_number_elem_6d1d2ni((void *)NULL, cx, NULL, t71, t72);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l38 = t73;
        uint8_t t74 = (uint8_t)((((uint8_t *)&gm_l38))[4] != 0);
        if (t74) {
            gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l38));
            gm_l13 = t75;
        } else {
            void * t76 = gm_l0;
            void * t77 = GM_LD(void *, ((uint8_t *)t76));
            gm_tl874t2atnlh3 t78 = gm_l4;
            void * t79 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t77, t78);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t79;
            goto gm_fret;
        }
    }
    {
        uint8_t t80 = gm_l11;
        if (t80) {
            gm_t88rcucg1b7uk t81 = gm_l10;
            gm_l14 = t81;
        } else {
            gm_t88rcucg1b7uk t82 = gm_l9;
            gm_l14 = t82;
        }
        void * t83 = gm_l0;
        gm_t88rcucg1b7uk t84 = gm_l14;
        uint8_t t85 = gm_f_is_compound_number_kbipjl5((void *)NULL, cx, NULL, t83, t84);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t85;
        gm_b16_8 t86;
        GM_ST(void *, (uint8_t *)&t86, (void *)(gm_sr486u97qk9sk));
        GM_ST(uintptr_t, (uint8_t *)&t86 + 8, (uintptr_t)(12));
        gm_l16 = t86;
        {
            {
                {
                    {
                        uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t88 = (uint8_t)(t87 == ((uint8_t)16ULL));
                        if (!t88) {
                            goto gm_lb4;
                        }
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t90 = (uint8_t)(t89 == ((uint8_t)17ULL));
                        if (!t90) {
                            goto gm_lb5;
                        }
                        goto gm_lb3;
                    }
gm_lb5:;
                    {
                        uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t92 = (uint8_t)(t91 == ((uint8_t)18ULL));
                        if (!t92) {
                            goto gm_lb6;
                        }
                        goto gm_lb3;
                    }
gm_lb6:;
                    {
                        uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t94 = (uint8_t)(t93 == ((uint8_t)19ULL));
                        if (!t94) {
                            goto gm_lb7;
                        }
                        goto gm_lb3;
                    }
gm_lb7:;
                    goto gm_lb2;
                }
gm_lb3:;
                void * t95 = gm_l0;
                gm_tl874t2atnlh3 t96 = gm_l4;
                gm_b16_8 t97 = gm_l16;
                gm_tnpifv20irnph t98;
                GM_ST(gm_b16_8, ((uint8_t *)&t98 + 0), t97);
                gm_f_format_vq3bur7((void *)&gm_l39, (void *)NULL, cx, NULL, t98);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t99 = (uint8_t)!((((uint8_t *)&gm_l39))[0] != 0);
                if (!t99) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l39) + 8, gm_srci09ctgf0djoe, 48, 28);
                gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l39) + 8));
                gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&t100));
                gm_b0_1 t102 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t95, t96, t101);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t103 = gm_l0;
                void * t104 = GM_LD(void *, ((uint8_t *)t103));
                gm_tl874t2atnlh3 t105 = gm_l4;
                void * t106 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t104, t105);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t106;
                goto gm_fret;
            }
gm_lb2:;
            {
                goto gm_lb1;
            }
gm_lb8:;
            gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 46, 5);
        }
gm_lb1:;
        gm_ts6oqppjh0ba3 t107 = gm_l1;
        gm_t9qkh0rsooc8d t108;
        GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)3ULL));
        gm_t9qkh0rsooc8d t109;
        GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)3ULL));
        gm_t9qkh0rsooc8d t110;
        GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)3ULL));
        gm_t9qkh0rsooc8d t111;
        GM_ST(uint8_t, ((uint8_t *)&t111 + 0), ((uint8_t)3ULL));
        gm_ts6oqppjh0ba3 t112;
        GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t112 + 1), t108);
        gm_ts6oqppjh0ba3 t113;
        GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)1ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t113 + 1), t109);
        gm_ts6oqppjh0ba3 t114;
        GM_ST(uint8_t, ((uint8_t *)&t114 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t114 + 1), t110);
        gm_ts6oqppjh0ba3 t115;
        GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)3ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t115 + 1), t111);
        gm_t6htphat2tk14 t116;
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t116 + 0), t112);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t116 + 2), t113);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t116 + 4), t114);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t116 + 6), t115);
        uint8_t t117 = 0;
        if (gm_eqbqb4gb1d92(((uint8_t *)&t116) + 0, ((uint8_t *)&t107))) t117 = 1;
        if (gm_eqbqb4gb1d92(((uint8_t *)&t116) + 2, ((uint8_t *)&t107))) t117 = 1;
        if (gm_eqbqb4gb1d92(((uint8_t *)&t116) + 4, ((uint8_t *)&t107))) t117 = 1;
        if (gm_eqbqb4gb1d92(((uint8_t *)&t116) + 6, ((uint8_t *)&t107))) t117 = 1;
        uint8_t t118 = (uint8_t)(t117);
        if (t118) {
            {
                void * t119 = gm_l0;
                gm_tl874t2atnlh3 t120 = gm_l4;
                gm_b16_8 t121 = gm_l8;
                gm_b16_8 t122 = gm_l16;
                gm_t6j6smj7qoctu t123;
                GM_ST(gm_b16_8, ((uint8_t *)&t123 + 0), t121);
                GM_ST(gm_b16_8, ((uint8_t *)&t123 + 16), t122);
                gm_f_format_1oelod5((void *)&gm_l40, (void *)NULL, cx, NULL, &t123);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t124 = (uint8_t)!((((uint8_t *)&gm_l40))[0] != 0);
                if (!t124) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l40) + 8, gm_srci09ctgf0djoe, 54, 24);
                gm_b16_8 t125 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l40) + 8));
                gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
                gm_b0_1 t127 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t119, t120, t126);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t128 = gm_l0;
            void * t129 = GM_LD(void *, ((uint8_t *)t128));
            gm_tl874t2atnlh3 t130 = gm_l4;
            void * t131 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t129, t130);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t131;
            goto gm_fret;
        }
    }
    {
        {
            {
                uint8_t t132 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                uint8_t t133 = (uint8_t)(t132 == ((uint8_t)3ULL));
                if (!t133) {
                    goto gm_lb10;
                }
                gm_l42 = ((uint8_t)1);
                goto gm_lb9;
            }
gm_lb10:;
            {
                gm_l42 = ((uint8_t)0);
                goto gm_lb9;
            }
gm_lb11:;
            gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 57, 14);
        }
gm_lb9:;
        uint8_t t134 = gm_l42;
        if (t134) {
            gm_l41 = ((uint8_t)1);
        } else {
            gm_ts6oqppjh0ba3 t135 = gm_l1;
            uint8_t t136 = GM_LD(uint8_t, (((uint8_t *)&t135) + 0));
            uint8_t t137 = (uint8_t)((t136 == ((uint8_t)6ULL)));
            gm_ts6oqppjh0ba3 t138;
            GM_ST(uint8_t, (uint8_t *)&t138 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t138 + 0), ((uint8_t)6ULL));
            gm_l41 = t137;
        }
        uint8_t t139 = gm_l41;
        gm_l17 = t139;
        uint8_t t140 = gm_l17;
        if (t140) {
            uint8_t t141 = gm_l11;
            uint8_t t142 = (uint8_t)!t141;
            if (t142) {
                gm_l43 = ((uint8_t)1);
            } else {
                uint8_t t143 = gm_l15;
                gm_l43 = t143;
            }
            uint8_t t144 = gm_l43;
            if (t144) {
                void * t145 = gm_l0;
                gm_tl874t2atnlh3 t146 = gm_l4;
                gm_b16_8 t147;
                GM_ST(void *, (uint8_t *)&t147, (void *)(gm_ssnn9u3skptri));
                GM_ST(uintptr_t, (uint8_t *)&t147 + 8, (uintptr_t)(74));
                gm_b0_1 t148 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t145, t146, t147);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t149 = gm_l0;
                void * t150 = GM_LD(void *, ((uint8_t *)t149));
                gm_tl874t2atnlh3 t151 = gm_l4;
                void * t152 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t150, t151);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t152;
                goto gm_fret;
            }
            void * t153 = gm_l0;
            void * t154 = (void *)(((uint8_t *)t153) + 96);
            void * t155 = gm_l5;
            void * t156 = gm_l7;
            gm_t88rcucg1b7uk t157 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t156));
            gm_t9qkh0rsooc8d t158;
            GM_ST(uint8_t, ((uint8_t *)&t158 + 0), ((uint8_t)1ULL));
            uint8_t t159 = gm_f_require_unsigned_0fhlknt((void *)NULL, cx, NULL, t154, t155, t157, t158);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t160 = (uint8_t)!t159;
            if (t160) {
                void * t161 = gm_l0;
                void * t162 = gm_l7;
                gm_tl874t2atnlh3 t163 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t162) + 72));
                void * t164 = gm_l0;
                gm_t88rcucg1b7uk t165 = gm_l10;
                gm_b16_8 t166 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t164, t165);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t167;
                GM_ST(gm_b16_8, ((uint8_t *)&t167 + 0), t166);
                gm_f_format_pdashts((void *)&gm_l44, (void *)NULL, cx, NULL, t167);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t168 = (uint8_t)!((((uint8_t *)&gm_l44))[0] != 0);
                if (!t168) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l44) + 8, gm_srci09ctgf0djoe, 65, 30);
                gm_b16_8 t169 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l44) + 8));
                gm_b16_8 t170 = GM_LD(gm_b16_8, ((uint8_t *)&t169));
                gm_b0_1 t171 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t161, t163, t170);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t172 = gm_l0;
                void * t173 = GM_LD(void *, ((uint8_t *)t172));
                gm_tl874t2atnlh3 t174 = gm_l4;
                void * t175 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t173, t174);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t175;
                goto gm_fret;
            }
        } else {
            uint8_t t176 = gm_l15;
            if (t176) {
                void * t177 = gm_l5;
                void * t178 = gm_l0;
                gm_t88rcucg1b7uk t179 = gm_l9;
                gm_t88rcucg1b7uk t180 = gm_l10;
                gm_tl874t2atnlh3 t181 = gm_l4;
                gm_b16_8 t182 = gm_l8;
                gm_tnpifv20irnph t183;
                GM_ST(gm_b16_8, ((uint8_t *)&t183 + 0), t182);
                gm_f_format_ko5t8rr((void *)&gm_l45, (void *)NULL, cx, NULL, t183);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t184 = (uint8_t)!((((uint8_t *)&gm_l45))[0] != 0);
                if (!t184) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l45) + 8, gm_srci09ctgf0djoe, 69, 57);
                gm_b16_8 t185 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l45) + 8));
                gm_b16_8 t186 = GM_LD(gm_b16_8, ((uint8_t *)&t185));
                gm_t88rcucg1b7uk t187 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t178, t179, t180, t181, t186);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t188 = gm_f_is_error_8k27gd1(t177, GM_CONV(gm_csguankko4lmhd, t187));
                if (t188) {
                    void * t189 = gm_l0;
                    void * t190 = GM_LD(void *, ((uint8_t *)t189));
                    gm_tl874t2atnlh3 t191 = gm_l4;
                    void * t192 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t190, t191);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t192;
                    goto gm_fret;
                }
            } else {
                {
                    {
                        uint8_t t193 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t194 = (uint8_t)(t193 == ((uint8_t)2ULL));
                        if (!t194) {
                            goto gm_lb13;
                        }
                        gm_l47 = ((uint8_t)1);
                        goto gm_lb12;
                    }
gm_lb13:;
                    {
                        gm_l47 = ((uint8_t)0);
                        goto gm_lb12;
                    }
gm_lb14:;
                    gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 72, 19);
                }
gm_lb12:;
                uint8_t t195 = gm_l47;
                if (t195) {
                    gm_l46 = ((uint8_t)1);
                } else {
                    gm_ts6oqppjh0ba3 t196 = gm_l1;
                    uint8_t t197 = GM_LD(uint8_t, (((uint8_t *)&t196) + 0));
                    uint8_t t198 = (uint8_t)((t197 == ((uint8_t)4ULL)));
                    gm_ts6oqppjh0ba3 t199;
                    GM_ST(uint8_t, (uint8_t *)&t199 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t199 + 0), ((uint8_t)4ULL));
                    if (t198) {
                        uint8_t t200 = gm_l11;
                        gm_l48 = t200;
                    } else {
                        gm_l48 = ((uint8_t)0);
                    }
                    uint8_t t201 = gm_l48;
                    gm_l46 = t201;
                }
                uint8_t t202 = gm_l46;
                gm_l18 = t202;
                uint8_t t203 = gm_l18;
                uint8_t t204 = (uint8_t)!t203;
                if (t204) {
                    {
                        {
                            uint8_t t205 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t206 = (uint8_t)(t205 == ((uint8_t)4ULL));
                            if (!t206) {
                                goto gm_lb16;
                            }
                            gm_b16_8 t207;
                            GM_ST(void *, (uint8_t *)&t207, (void *)(gm_sjsojd1o1489e));
                            GM_ST(uintptr_t, (uint8_t *)&t207 + 8, (uintptr_t)(33));
                            gm_l19 = t207;
                            goto gm_lb15;
                        }
gm_lb16:;
                        {
                            {
                                {
                                    uint8_t t208 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t209 = (uint8_t)(t208 == ((uint8_t)0ULL));
                                    if (!t209) {
                                        goto gm_lb19;
                                    }
                                    goto gm_lb18;
                                }
gm_lb19:;
                                {
                                    uint8_t t210 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t211 = (uint8_t)(t210 == ((uint8_t)1ULL));
                                    if (!t211) {
                                        goto gm_lb20;
                                    }
                                    goto gm_lb18;
                                }
gm_lb20:;
                                goto gm_lb17;
                            }
gm_lb18:;
                            gm_b16_8 t212 = gm_l16;
                            gm_tnpifv20irnph t213;
                            GM_ST(gm_b16_8, ((uint8_t *)&t213 + 0), t212);
                            gm_f_format_jn4ifp1((void *)&gm_l49, (void *)NULL, cx, NULL, t213);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t214 = (uint8_t)!((((uint8_t *)&gm_l49))[0] != 0);
                            if (!t214) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l49) + 8, gm_srci09ctgf0djoe, 76, 37);
                            gm_b16_8 t215 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l49) + 8));
                            gm_b16_8 t216 = GM_LD(gm_b16_8, ((uint8_t *)&t215));
                            gm_l19 = t216;
                            goto gm_lb15;
                        }
gm_lb17:;
                        {
                            gm_b16_8 t217;
                            GM_ST(void *, (uint8_t *)&t217, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t217 + 8, (uintptr_t)(0));
                            gm_l19 = t217;
                            goto gm_lb15;
                        }
gm_lb21:;
                        gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 74, 28);
                    }
gm_lb15:;
                    void * t218 = gm_l0;
                    gm_t88rcucg1b7uk t219 = gm_l9;
                    gm_b16_8 t220 = gm_f_describe_operand_509et87((void *)NULL, cx, NULL, t218, t219);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l20 = t220;
                    void * t221 = gm_l0;
                    gm_t88rcucg1b7uk t222 = gm_l10;
                    gm_b16_8 t223 = gm_f_describe_operand_509et87((void *)NULL, cx, NULL, t221, t222);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l21 = t223;
                    {
                        void * t224 = gm_l0;
                        gm_tl874t2atnlh3 t225 = gm_l4;
                        gm_b16_8 t226 = gm_l8;
                        void * t227 = gm_l0;
                        gm_t88rcucg1b7uk t228 = gm_l12;
                        gm_b16_8 t229 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t227, t228);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t230 = gm_l20;
                        gm_b16_8 t231 = gm_l21;
                        gm_b16_8 t232 = gm_l19;
                        gm_tud7oovfvnf43 t233;
                        GM_ST(gm_b16_8, ((uint8_t *)&t233 + 0), t226);
                        GM_ST(gm_b16_8, ((uint8_t *)&t233 + 16), t229);
                        GM_ST(gm_b16_8, ((uint8_t *)&t233 + 32), t230);
                        GM_ST(gm_b16_8, ((uint8_t *)&t233 + 48), t231);
                        GM_ST(gm_b16_8, ((uint8_t *)&t233 + 64), t232);
                        gm_f_format_p0j9lf7((void *)&gm_l50, (void *)NULL, cx, NULL, &t233);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t234 = (uint8_t)!((((uint8_t *)&gm_l50))[0] != 0);
                        if (!t234) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l50) + 8, gm_srci09ctgf0djoe, 81, 28);
                        gm_b16_8 t235 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l50) + 8));
                        gm_b16_8 t236 = GM_LD(gm_b16_8, ((uint8_t *)&t235));
                        gm_b0_1 t237 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t224, t225, t236);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t238 = gm_l0;
                    void * t239 = GM_LD(void *, ((uint8_t *)t238));
                    gm_tl874t2atnlh3 t240 = gm_l4;
                    void * t241 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t239, t240);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t241;
                    goto gm_fret;
                }
                void * t242 = gm_l0;
                void * t243 = (void *)(((uint8_t *)t242) + 96);
                void * t244 = gm_l5;
                gm_t88rcucg1b7uk t245 = gm_l14;
                gm_t88rcucg1b7uk t246 = gm_l13;
                gm_t9qkh0rsooc8d t247 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t243, t244, t245, t246);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l52 = t247;
                {
                    {
                        uint8_t t248 = (uint8_t)!((((uint8_t *)&gm_l52))[0] != 0);
                        if (t248) {
                            goto gm_lb23;
                        }
                        gm_l51 = ((uint8_t)1);
                        goto gm_lb22;
                    }
gm_lb23:;
                    {
                        gm_l51 = ((uint8_t)0);
                        goto gm_lb22;
                    }
gm_lb24:;
                    gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 84, 12);
                }
gm_lb22:;
                uint8_t t249 = gm_l51;
                if (t249) {
                    void * t250 = gm_l0;
                    void * t251 = gm_l0;
                    void * t252 = (void *)(((uint8_t *)t251) + 96);
                    void * t253 = gm_l0;
                    void * t254 = GM_LD(void *, ((uint8_t *)t253));
                    gm_t88rcucg1b7uk t255 = gm_l14;
                    gm_t88rcucg1b7uk t256 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t252, t254, t255);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t257 = gm_f_describe_operand_509et87((void *)NULL, cx, NULL, t250, t256);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t257;
                    {
                        void * t258 = gm_l0;
                        gm_tl874t2atnlh3 t259 = gm_l4;
                        gm_b16_8 t260 = gm_l8;
                        void * t261 = gm_l0;
                        gm_t88rcucg1b7uk t262 = gm_l12;
                        gm_b16_8 t263 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t261, t262);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t264 = gm_l0;
                        gm_t88rcucg1b7uk t265 = gm_l13;
                        gm_b16_8 t266 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t264, t265);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t267 = gm_l22;
                        gm_t0uuhaljsf410 t268;
                        GM_ST(gm_b16_8, ((uint8_t *)&t268 + 0), t260);
                        GM_ST(gm_b16_8, ((uint8_t *)&t268 + 16), t263);
                        GM_ST(gm_b16_8, ((uint8_t *)&t268 + 32), t266);
                        GM_ST(gm_b16_8, ((uint8_t *)&t268 + 48), t267);
                        gm_f_format_davqh84((void *)&gm_l53, (void *)NULL, cx, NULL, &t268);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t269 = (uint8_t)!((((uint8_t *)&gm_l53))[0] != 0);
                        if (!t269) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l53) + 8, gm_srci09ctgf0djoe, 86, 28);
                        gm_b16_8 t270 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l53) + 8));
                        gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&t270));
                        gm_b0_1 t272 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t258, t259, t271);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t273 = gm_l0;
                    void * t274 = GM_LD(void *, ((uint8_t *)t273));
                    gm_tl874t2atnlh3 t275 = gm_l4;
                    void * t276 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t274, t275);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t276;
                    goto gm_fret;
                }
            }
        }
    }
    {
        void * t277 = gm_l0;
        void * t278 = GM_LD(void *, ((uint8_t *)t277));
        void * t279 = (void *)(((uint8_t *)t278) + 8);
        gm_t88rcucg1b7uk t280 = gm_l12;
        gm_f_math_vector_parts_49c7865((void *)&gm_l54, t279, GM_CONV(gm_csguankko4lmhd, t280));
        uint8_t t281 = (uint8_t)((((uint8_t *)&gm_l54))[16] != 0);
        if (!t281) gm_trap("unwrap of null", gm_srci09ctgf0djoe, 90, 10);
        gm_tlcm4lvu3g1a8 t282 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l54));
        gm_l55 = t282;
        uint64_t t283 = GM_LD(uint64_t, ((uint8_t *)&gm_l55));
        gm_l23 = t283;
        gm_trqfvmjtt4sij t284;
        gm_f_list_ir0h3tc_2((void *)&t284, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l24 = t284;
        void * t285 = gm_l0;
        void * t286 = gm_l6;
        void * t287 = (void *)((uint8_t *)&F.l24);
        void * t288 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t285, t286, t287);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l25 = t288;
        void * t289 = gm_l0;
        void * t290 = gm_l7;
        void * t291 = (void *)((uint8_t *)&F.l24);
        void * t292 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t289, t290, t291);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l26 = t292;
        gm_trqfvmjtt4sij t293;
        gm_f_list_vp1djv1_2((void *)&t293, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l27 = t293;
        gm_l29 = ((uint64_t)0ULL);
        uint64_t t294 = gm_l23;
        gm_l28 = t294;
        {
            for (;;) {
                uint64_t t295 = gm_l29;
                uint64_t t296 = gm_l28;
                uint8_t t297 = (t295 < t296);
                if (!t297) {
                    goto gm_lb25;
                }
                {
                    {
                        {
                            uint64_t t298 = gm_l29;
                            gm_l30 = t298;
                            uint8_t t299 = gm_l11;
                            if (t299) {
                                void * t300 = gm_l0;
                                void * t301 = gm_l25;
                                gm_t88rcucg1b7uk t302 = gm_l13;
                                uint64_t t303 = gm_l30;
                                void * t304 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t300, t301, t302, t303);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l31 = t304;
                            } else {
                                void * t305 = gm_l25;
                                gm_l31 = t305;
                            }
                            uint8_t t306 = gm_l11;
                            uint8_t t307 = (uint8_t)!t306;
                            if (t307) {
                                gm_l56 = ((uint8_t)1);
                            } else {
                                uint8_t t308 = gm_l15;
                                gm_l56 = t308;
                            }
                            uint8_t t309 = gm_l56;
                            if (t309) {
                                void * t310 = gm_l0;
                                void * t311 = gm_l26;
                                gm_t88rcucg1b7uk t312 = gm_l13;
                                uint64_t t313 = gm_l30;
                                void * t314 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t310, t311, t312, t313);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l32 = t314;
                            } else {
                                void * t315 = gm_l26;
                                gm_l32 = t315;
                            }
                            void * t316 = gm_l0;
                            void * t317 = GM_LD(void *, ((uint8_t *)t316));
                            gm_tl874t2atnlh3 t318 = gm_l4;
                            void * t319 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t317, t318);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l33 = t319;
                            uint8_t t320 = gm_l17;
                            if (t320) {
                                {
                                    void * t321 = gm_l0;
                                    void * t322 = (void *)(((uint8_t *)t321) + 304);
                                    gm_t88rcucg1b7uk t323 = gm_l13;
                                    gm_tl874t2atnlh3 t324 = gm_l4;
                                    gm_b16_8 t325 = gm_l8;
                                    gm_t91vm1g0k2rpm t326;
                                    GM_ST(uint16_t, (uint8_t *)&t326 + 34, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t326 + 36, 0);
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t326 + 0), t323);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t326 + 4), t324);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t326 + 16), t325);
                                    GM_ST(uint8_t, ((uint8_t *)&t326 + 32), ((uint8_t)1));
                                    GM_ST(uint8_t, ((uint8_t *)&t326 + 33), ((uint8_t)0));
                                    gm_tpm220j5qhjke t327;
                                    GM_ST(uint8_t, (uint8_t *)&t327 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t327 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t327 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t327 + 0), ((uint8_t)3ULL));
                                    GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t327 + 8), t326);
                                    gm_tftb1odc739t5 t328 = gm_f_push_7koe9lk(t322, &t327);
                                    gm_l57 = t328;
                                }
                                uint8_t t329 = (uint8_t)!((((uint8_t *)&gm_l57))[0] != 0);
                                if (!t329) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l57) + 1, gm_srci09ctgf0djoe, 100, 13);
                                {
                                    {
                                        uint8_t t330 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                        uint8_t t331 = (uint8_t)(t330 == ((uint8_t)3ULL));
                                        if (!t331) {
                                            goto gm_lb31;
                                        }
                                        gm_t9qkh0rsooc8d t332 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                                        gm_l34 = t332;
                                        gm_t9qkh0rsooc8d t333 = gm_l34;
                                        gm_ts6oqppjh0ba3 t334;
                                        GM_ST(uint8_t, ((uint8_t *)&t334 + 0), ((uint8_t)3ULL));
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t334 + 1), t333);
                                        gm_l35 = t334;
                                        goto gm_lb30;
                                    }
gm_lb31:;
                                    gm_ts6oqppjh0ba3 t335;
                                    GM_ST(uint8_t, (uint8_t *)&t335 + 1, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t335 + 0), ((uint8_t)6ULL));
                                    gm_l35 = t335;
                                }
gm_lb30:;
                                {
                                    gm_t88rcucg1b7uk t336 = gm_l13;
                                    gm_ts6oqppjh0ba3 t337 = gm_l35;
                                    void * t338 = gm_l31;
                                    void * t339 = gm_l32;
                                    gm_trl9d7m1k5lbd t340;
                                    GM_ST(uint16_t, (uint8_t *)&t340 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t340 + 4, 0);
                                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t340 + 0), t337);
                                    GM_ST(void *, ((uint8_t *)&t340 + 8), t338);
                                    GM_ST(void *, ((uint8_t *)&t340 + 16), t339);
                                    gm_tl874t2atnlh3 t341 = gm_l4;
                                    gm_tmun1frmr8p8u t342;
                                    memset(&t342, 0, sizeof t342);
                                    GM_ST(uint8_t, ((uint8_t *)&t342 + 0), ((uint8_t)29ULL));
                                    GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t342 + 8), t340);
                                    void * t343 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t336, &t342, t341);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l33 = t343;
                                }
                            } else {
                                void * t344 = gm_l0;
                                gm_ts6oqppjh0ba3 t345 = gm_l1;
                                void * t346 = gm_l31;
                                void * t347 = gm_l32;
                                gm_tl874t2atnlh3 t348 = gm_l4;
                                void * t349 = gm_f_arith_op_hsstk43((void *)NULL, cx, NULL, t344, t345, t346, t347, t348);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l33 = t349;
                            }
                            void * t350 = gm_l5;
                            void * t351 = gm_l33;
                            gm_t88rcucg1b7uk t352 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t351));
                            uint8_t t353 = gm_f_is_error_8k27gd1(t350, GM_CONV(gm_csguankko4lmhd, t352));
                            if (t353) {
                                void * t354 = gm_l33;
                                F.ret = t354;
                                goto gm_fret;
                            }
                            void * t355 = (void *)((uint8_t *)&F.l27);
                            void * t356 = gm_l33;
                            gm_tftb1odc739t5 t357 = gm_f_push_d943vgp_2(t355, &(*(gm_th7vjdre624ls *)((uint8_t *)t356)));
                            gm_l58 = t357;
                            uint8_t t358 = (uint8_t)!((((uint8_t *)&gm_l58))[0] != 0);
                            if (!t358) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l58) + 1, gm_srci09ctgf0djoe, 107, 9);
                            goto gm_lb28;
                        }
gm_lb29:;
                        gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 95, 5);
                    }
gm_lb28:;
                }
gm_lb27:;
                uint64_t t359 = gm_l29;
                uint64_t r360; bool o361 = __builtin_add_overflow(t359, ((uint64_t)1ULL), &r360);
                uint64_t t362 = r360;
                gm_l29 = t362;
            }
        }
gm_lb25:;
    }
    {
        gm_t88rcucg1b7uk t363 = gm_l12;
        gm_b16_8 t364 = GM_LD(gm_b16_8, ((uint8_t *)&F.l27));
        gm_tl874t2atnlh3 t365 = gm_l4;
        gm_tmun1frmr8p8u t366;
        memset(&t366, 0, sizeof t366);
        GM_ST(uint8_t, ((uint8_t *)&t366 + 0), ((uint8_t)35ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t366 + 8), t364);
        void * t367 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t363, &t366, t365);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l36 = t367;
        gm_t88rcucg1b7uk t368 = gm_l12;
        gm_b16_8 t369 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
        void * t370 = gm_l36;
        gm_tl874t2atnlh3 t371 = gm_l4;
        void * t372 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t368, t369, t370, t371);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t372;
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
extern __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_compound_number_elem_6d1d2ni(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_compound_number_unary_4h478fs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_compound_number_unary_4h478fs F;
    void * gm_l0; /* cx */
    gm_t9qkh0rsooc8d gm_l1; /* op */
    void * gm_l2; /* v */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_t88rcucg1b7uk gm_l5; /* vt */
    gm_tlcm4lvu3g1a8 gm_l6; /* p */
    gm_t9qkh0rsooc8d gm_l7; /* top */
    uint8_t gm_l8; /* int_only */
    uint8_t gm_l9; /* signed_only */
    gm_b16_8 gm_l10; /* s */
    void * gm_l12; /* x */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    void * gm_l17; /* arr */
    GM_STACK_CHECK(&F, 1147u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tb7u19loo3j87 gm_l18;
    gm_tabb710d9mq2e gm_l19;
    gm_tftb1odc739t5 gm_l20;
    gm_tftb1odc739t5 gm_l21;
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, ((uint8_t *)t11));
    void * t13 = (void *)(((uint8_t *)t12) + 8);
    gm_l4 = t13;
    void * t14 = gm_l0;
    void * t15 = (void *)(((uint8_t *)t14) + 96);
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    void * t18 = gm_l2;
    gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t18));
    gm_t88rcucg1b7uk t20 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t15, t17, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t20;
    void * t21 = gm_l4;
    gm_t88rcucg1b7uk t22 = gm_l5;
    uint8_t t23 = gm_f_is_error_8k27gd1(t21, GM_CONV(gm_csguankko4lmhd, t22));
    if (t23) {
        void * t24 = gm_l0;
        void * t25 = GM_LD(void *, ((uint8_t *)t24));
        gm_tl874t2atnlh3 t26 = gm_l3;
        void * t27 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t25, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t27;
        goto gm_fret;
    }
    {
        void * t28 = gm_l4;
        gm_t88rcucg1b7uk t29 = gm_l5;
        gm_f_math_vector_parts_49c7865((void *)&gm_l18, t28, GM_CONV(gm_csguankko4lmhd, t29));
    }
    uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l18))[16] != 0);
    if (t30) {
        gm_tlcm4lvu3g1a8 t31 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l18));
        gm_l6 = t31;
    } else {
        void * t32 = gm_l0;
        void * t33 = GM_LD(void *, ((uint8_t *)t32));
        gm_tl874t2atnlh3 t34 = gm_l3;
        void * t35 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t33, t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t35;
        goto gm_fret;
    }
    gm_t9qkh0rsooc8d t36;
    GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)0ULL));
    gm_l7 = t36;
    gm_l8 = ((uint8_t)0);
    gm_l9 = ((uint8_t)0);
    gm_b16_8 t37;
    GM_ST(void *, (uint8_t *)&t37, (void *)(gm_skolmnfc0ccbd));
    GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(1));
    gm_l10 = t37;
    {
        {
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)0ULL));
            if (!t39) {
                goto gm_lb2;
            }
            gm_l9 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)1ULL));
            if (!t41) {
                goto gm_lb3;
            }
            gm_t9qkh0rsooc8d t42;
            GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)1ULL));
            gm_l7 = t42;
            gm_l8 = ((uint8_t)1);
            gm_b16_8 t43;
            GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sa831sfid0hf3));
            GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(1));
            gm_l10 = t43;
            goto gm_lb1;
        }
gm_lb3:;
        {
            void * t44 = gm_l0;
            gm_tl874t2atnlh3 t45 = gm_l3;
            void * t46 = gm_l0;
            gm_t88rcucg1b7uk t47 = gm_l5;
            gm_b16_8 t48 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t46, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t49;
            GM_ST(gm_b16_8, ((uint8_t *)&t49 + 0), t48);
            gm_f_format_6up4rm5((void *)&gm_l19, (void *)NULL, cx, NULL, t49);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t50 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
            if (!t50) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l19) + 8, gm_srci09ctgf0djoe, 131, 28);
            gm_b16_8 t51 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l19) + 8));
            gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
            gm_b0_1 t53 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t44, t45, t52);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t54 = gm_l0;
            void * t55 = GM_LD(void *, ((uint8_t *)t54));
            gm_tl874t2atnlh3 t56 = gm_l3;
            void * t57 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t55, t56);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t57;
            goto gm_fret;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 123, 5);
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t58;
        gm_f_list_ir0h3tc_2((void *)&t58, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t58;
    }
    void * t59 = gm_l0;
    void * t60 = gm_l2;
    void * t61 = (void *)((uint8_t *)&F.l11);
    void * t62 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t59, t60, t61);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t62;
    {
        gm_trqfvmjtt4sij t63;
        gm_f_list_vp1djv1_2((void *)&t63, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l13 = t63;
    }
    gm_l15 = ((uint64_t)0ULL);
    uint64_t t64 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
    gm_l14 = t64;
    {
        for (;;) {
            uint64_t t65 = gm_l15;
            uint64_t t66 = gm_l14;
            uint8_t t67 = (t65 < t66);
            if (!t67) {
                goto gm_lb5;
            }
            {
                {
                    {
                        uint64_t t68 = gm_l15;
                        gm_l16 = t68;
                        {
                            void * t69 = gm_l0;
                            void * t70 = (void *)(((uint8_t *)t69) + 304);
                            gm_t88rcucg1b7uk t71 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
                            gm_tl874t2atnlh3 t72 = gm_l3;
                            gm_b16_8 t73 = gm_l10;
                            uint8_t t74 = gm_l8;
                            uint8_t t75 = gm_l9;
                            gm_t91vm1g0k2rpm t76;
                            GM_ST(uint16_t, (uint8_t *)&t76 + 34, 0);
                            GM_ST(uint32_t, (uint8_t *)&t76 + 36, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t76 + 0), t71);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t76 + 4), t72);
                            GM_ST(gm_b16_8, ((uint8_t *)&t76 + 16), t73);
                            GM_ST(uint8_t, ((uint8_t *)&t76 + 32), t74);
                            GM_ST(uint8_t, ((uint8_t *)&t76 + 33), t75);
                            gm_tpm220j5qhjke t77;
                            GM_ST(uint8_t, (uint8_t *)&t77 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t77 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t77 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)3ULL));
                            GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t77 + 8), t76);
                            gm_tftb1odc739t5 t78 = gm_f_push_7koe9lk(t70, &t77);
                            gm_l20 = t78;
                        }
                        uint8_t t79 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
                        if (!t79) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l20) + 1, gm_srci09ctgf0djoe, 139, 9);
                        {
                            void * t80 = (void *)((uint8_t *)&F.l13);
                            gm_t88rcucg1b7uk t81 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
                            gm_t9qkh0rsooc8d t82 = gm_l7;
                            void * t83 = gm_l0;
                            void * t84 = gm_l12;
                            gm_t88rcucg1b7uk t85 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
                            uint64_t t86 = gm_l16;
                            void * t87 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t83, t84, t85, t86);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t8ghgl2jj0qha t88;
                            GM_ST(uint8_t, (uint8_t *)&t88 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t88 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t88 + 4, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t88 + 0), t82);
                            GM_ST(void *, ((uint8_t *)&t88 + 8), t87);
                            gm_tl874t2atnlh3 t89 = gm_l3;
                            gm_tmun1frmr8p8u t90;
                            memset(&t90, 0, sizeof t90);
                            GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)28ULL));
                            GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t90 + 8), t88);
                            void * t91 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t81, &t90, t89);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tftb1odc739t5 t92 = gm_f_push_d943vgp_2(t80, &(*(gm_th7vjdre624ls *)((uint8_t *)t91)));
                            gm_l21 = t92;
                        }
                        uint8_t t93 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
                        if (!t93) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l21) + 1, gm_srci09ctgf0djoe, 140, 9);
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 138, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t94 = gm_l15;
            uint64_t r95; bool o96 = __builtin_add_overflow(t94, ((uint64_t)1ULL), &r95);
            uint64_t t97 = r95;
            gm_l15 = t97;
        }
    }
gm_lb5:;
    {
        gm_t88rcucg1b7uk t98 = gm_l5;
        gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
        gm_tl874t2atnlh3 t100 = gm_l3;
        gm_tmun1frmr8p8u t101;
        memset(&t101, 0, sizeof t101);
        GM_ST(uint8_t, ((uint8_t *)&t101 + 0), ((uint8_t)35ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t101 + 8), t99);
        void * t102 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t98, &t101, t100);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l17 = t102;
    }
    gm_t88rcucg1b7uk t103 = gm_l5;
    gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
    void * t105 = gm_l17;
    gm_tl874t2atnlh3 t106 = gm_l3;
    void * t107 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t103, t104, t105, t106);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t107;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_describe_operand_509et87(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_describe_operand_509et87 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 268u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_taari1s0m51a7 gm_l2;
    gm_tabb710d9mq2e gm_l3;
    void * t6 = gm_l0;
    void * t7 = (void *)(((uint8_t *)t6) + 96);
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    void * t10 = (void *)(((uint8_t *)t9) + 8);
    gm_t88rcucg1b7uk t11 = gm_l1;
    gm_taari1s0m51a7 t12 = gm_f_var_kind_1sl5sig((void *)NULL, cx, NULL, t7, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t12;
    {
        {
            uint8_t t13 = (uint8_t)((((uint8_t *)&gm_l2))[1] != 0);
            if (!t13) {
                goto gm_lb2;
            }
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)0ULL));
            if (!t15) {
                goto gm_lb2;
            }
            gm_b16_8 t16;
            GM_ST(void *, (uint8_t *)&t16, (void *)(gm_sp66nadh171v3));
            GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(18));
            F.ret = t16;
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l2))[1] != 0);
            if (!t17) {
                goto gm_lb3;
            }
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)1ULL));
            if (!t19) {
                goto gm_lb3;
            }
            gm_b16_8 t20;
            GM_ST(void *, (uint8_t *)&t20, (void *)(gm_sf372rql24e3n));
            GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(16));
            F.ret = t20;
            goto gm_fret;
        }
gm_lb3:;
        {
            uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l2))[1] != 0);
            if (t21) {
                goto gm_lb4;
            }
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 22, 5);
    }
gm_lb1:;
    void * t22 = gm_l0;
    void * t23 = gm_l0;
    void * t24 = (void *)(((uint8_t *)t23) + 96);
    void * t25 = gm_l0;
    void * t26 = GM_LD(void *, ((uint8_t *)t25));
    gm_t88rcucg1b7uk t27 = gm_l1;
    gm_t88rcucg1b7uk t28 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t24, t26, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t29 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t22, t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tnpifv20irnph t30;
    GM_ST(gm_b16_8, ((uint8_t *)&t30 + 0), t29);
    gm_f_format_h4jcodi((void *)&gm_l3, (void *)NULL, cx, NULL, t30);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t31 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (!t31) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l3) + 8, gm_srci09ctgf0djoe, 27, 12);
    gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l3) + 8));
    gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
    F.ret = t33;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint8_t gm_f_is_compound_number_kbipjl5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void * gm_f_math_elem_iuerhch(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint64_t a3) {
    struct gm_fr_math_elem_iuerhch F;
    void * gm_l0; /* cx */
    void * gm_l1; /* v */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    uint64_t gm_l3; /* i */
    void * gm_l4; /* index */
    GM_STACK_CHECK(&F, 364u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, ((uint8_t *)t2));
        void * t4 = (void *)(((uint8_t *)t3) + 8);
        gm_t88rcucg1b7uk t5 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t6 = gm_l3;
        gm_tbci5ospk5nnn t7;
        gm_f_from_u64_ud13q5v((void *)&t7, (void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t8 = gm_l1;
        gm_tl874t2atnlh3 t9 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t8) + 72));
        gm_tmun1frmr8p8u t10;
        GM_ST(uint8_t, (uint8_t *)&t10 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t10 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t10 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t10 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t10 + 8), t7);
        void * t11 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t5, &t10, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t11;
    }
    {
        gm_t88rcucg1b7uk t12 = gm_l2;
        void * t13 = gm_l1;
        void * t14 = gm_l4;
        gm_tlcl4u558l6p5 t15;
        GM_ST(uint8_t, (uint8_t *)&t15 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t15 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t15 + 20, 0);
        GM_ST(void *, ((uint8_t *)&t15 + 0), t13);
        GM_ST(void *, ((uint8_t *)&t15 + 8), t14);
        GM_ST(uint8_t, ((uint8_t *)&t15 + 16), ((uint8_t)0));
        void * t16 = gm_l1;
        gm_tl874t2atnlh3 t17 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t16) + 72));
        gm_tmun1frmr8p8u t18;
        memset(&t18, 0, sizeof t18);
        GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)19ULL));
        GM_ST(gm_tlcl4u558l6p5, ((uint8_t *)&t18 + 8), t15);
        void * t19 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t12, &t18, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t19;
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
__attribute__((aligned(4))) void * gm_f_math_vector_conversion_0cttjm0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_math_vector_conversion_0cttjm0 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* target */
    void * gm_l2; /* x */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_t88rcucg1b7uk gm_l5; /* st */
    uint64_t gm_l6; /* n */
    gm_t88rcucg1b7uk gm_l7; /* a */
    uint64_t gm_l8; /* m */
    gm_t88rcucg1b7uk gm_l9; /* b */
    uint8_t gm_l10; /* both */
    gm_tn3r4rvlh0rsv gm_l11; /* <temporary array> */
    void * gm_l13; /* v */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* i */
    gm_tn3r4rvlh0rsv gm_l18; /* <temporary array> */
    void * gm_l19; /* arr */
    gm_b16_8 gm_l20; /* why */
    GM_STACK_CHECK(&F, 1885u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t53at80pfdus3 gm_l21;
    gm_t53at80pfdus3 gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    gm_tftb1odc739t5 gm_l26;
    gm_tabb710d9mq2e gm_l27;
    gm_tabb710d9mq2e gm_l28;
    gm_tabb710d9mq2e gm_l29;
    gm_tabb710d9mq2e gm_l30;
    {
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, ((uint8_t *)t19));
        void * t21 = (void *)(((uint8_t *)t20) + 8);
        gm_l4 = t21;
        void * t22 = gm_l0;
        void * t23 = (void *)(((uint8_t *)t22) + 96);
        void * t24 = gm_l0;
        void * t25 = GM_LD(void *, ((uint8_t *)t24));
        void * t26 = gm_l2;
        gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t26));
        gm_t88rcucg1b7uk t28 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t23, t25, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t28;
        {
            {
                void * t29 = gm_l4;
                gm_t88rcucg1b7uk t30 = gm_l1;
                uint8_t t31 = gm_f_is_math_vector_09mtuao(t29, GM_CONV(gm_csguankko4lmhd, t30));
                uint8_t t32 = (uint8_t)!t31;
                if (!t32) {
                    goto gm_lb2;
                }
                void * t33 = gm_l4;
                gm_t88rcucg1b7uk t34 = gm_l5;
                uint8_t t35 = gm_f_is_math_vector_09mtuao(t33, GM_CONV(gm_csguankko4lmhd, t34));
                uint8_t t36 = (uint8_t)!t35;
                if (!t36) {
                    goto gm_lb2;
                }
                F.ret = ((void *)0);
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                void * t37 = gm_l4;
                gm_t88rcucg1b7uk t38 = gm_l5;
                gm_f_kind_jcnt4hm((void *)&gm_l21, t37, GM_CONV(gm_csguankko4lmhd, t38));
                uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                uint8_t t40 = (uint8_t)(t39 == ((uint8_t)11ULL));
                if (!t40) {
                    goto gm_lb4;
                }
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                gm_l6 = t41;
                gm_t88rcucg1b7uk t42 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l21) + 8) + 8));
                gm_l7 = t42;
                {
                    {
                        {
                            void * t43 = gm_l4;
                            gm_t88rcucg1b7uk t44 = gm_l1;
                            gm_f_kind_jcnt4hm((void *)&gm_l22, t43, GM_CONV(gm_csguankko4lmhd, t44));
                        }
                        uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 0));
                        uint8_t t46 = (uint8_t)(t45 == ((uint8_t)11ULL));
                        if (!t46) {
                            goto gm_lb6;
                        }
                        uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                        gm_l8 = t47;
                        gm_t88rcucg1b7uk t48 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l22) + 8) + 8));
                        gm_l9 = t48;
                        void * t49 = gm_l4;
                        gm_t88rcucg1b7uk t50 = gm_l5;
                        uint8_t t51 = gm_f_is_math_vector_09mtuao(t49, GM_CONV(gm_csguankko4lmhd, t50));
                        if (t51) {
                            void * t52 = gm_l4;
                            gm_t88rcucg1b7uk t53 = gm_l1;
                            uint8_t t54 = gm_f_is_math_vector_09mtuao(t52, GM_CONV(gm_csguankko4lmhd, t53));
                            gm_l23 = t54;
                        } else {
                            gm_l23 = ((uint8_t)0);
                        }
                        uint8_t t55 = gm_l23;
                        gm_l10 = t55;
                        {
                            {
                                uint64_t t56 = gm_l6;
                                uint64_t t57 = gm_l8;
                                uint8_t t58 = ((t56 == t57));
                                if (!t58) {
                                    goto gm_lb8;
                                }
                                gm_t88rcucg1b7uk t59 = gm_l7;
                                gm_t88rcucg1b7uk t60 = gm_l9;
                                uint8_t t61 = (gm_eq9m6mvtmgde(((uint8_t *)&t59), ((uint8_t *)&t60)));
                                if (!t61) {
                                    goto gm_lb8;
                                }
                                uint8_t t62 = gm_l10;
                                if (t62) {
                                    gm_l25 = ((uint8_t)1);
                                } else {
                                    void * t63 = gm_l4;
                                    gm_t88rcucg1b7uk t64 = gm_l5;
                                    uint8_t t65 = gm_f_plain_ammlio2(t63, GM_CONV(gm_csguankko4lmhd, t64));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l25 = t65;
                                }
                                uint8_t t66 = gm_l25;
                                if (t66) {
                                    gm_l24 = ((uint8_t)1);
                                } else {
                                    void * t67 = gm_l4;
                                    gm_t88rcucg1b7uk t68 = gm_l1;
                                    uint8_t t69 = gm_f_plain_ammlio2(t67, GM_CONV(gm_csguankko4lmhd, t68));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l24 = t69;
                                }
                                uint8_t t70 = gm_l24;
                                if (!t70) {
                                    goto gm_lb8;
                                }
                                gm_t88rcucg1b7uk t71 = gm_l1;
                                void * t72 = gm_l2;
                                gm_tn3r4rvlh0rsv t73;
                                GM_ST(void *, ((uint8_t *)&t73 + 0), t72);
                                gm_t8588ma2cr9d7 t74;
                                GM_ST(uint8_t, (uint8_t *)&t74 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t74 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t74 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t74 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)8ULL));
                                gm_l11 = t73;
                                void * t75 = (void *)((uint8_t *)&gm_l11);
                                uint64_t t76 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t77;
                                GM_ST(void *, (uint8_t *)&t77, (void *)(((uint8_t *)t75 + (uintptr_t)((uint64_t)0ULL) * 8)));
                                GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(t76));
                                gm_tl874t2atnlh3 t78 = gm_l3;
                                void * t79 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t74, t71, t77, t78);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t79;
                                goto gm_fret;
                            }
gm_lb8:;
                        }
gm_lb7:;
                        {
                            {
                                uint8_t t80 = gm_l10;
                                if (!t80) {
                                    goto gm_lb10;
                                }
                                uint64_t t81 = gm_l6;
                                uint64_t t82 = gm_l8;
                                uint8_t t83 = ((t81 == t82));
                                if (!t83) {
                                    goto gm_lb10;
                                }
                                void * t84 = gm_l0;
                                void * t85 = GM_LD(void *, ((uint8_t *)t84));
                                gm_t88rcucg1b7uk t86 = gm_l7;
                                gm_t88rcucg1b7uk t87 = gm_l9;
                                uint8_t t88 = gm_f_lossless_a54o69s(t85, GM_CONV(gm_csguankko4lmhd, t86), GM_CONV(gm_csguankko4lmhd, t87));
                                if (!t88) {
                                    goto gm_lb10;
                                }
                                {
                                    gm_trqfvmjtt4sij t89;
                                    gm_f_list_ir0h3tc_2((void *)&t89, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l12 = t89;
                                }
                                void * t90 = gm_l0;
                                void * t91 = gm_l2;
                                void * t92 = (void *)((uint8_t *)&F.l12);
                                void * t93 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t90, t91, t92);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l13 = t93;
                                {
                                    gm_trqfvmjtt4sij t94;
                                    gm_f_list_vp1djv1_2((void *)&t94, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l14 = t94;
                                }
                                gm_l16 = ((uint64_t)0ULL);
                                uint64_t t95 = gm_l6;
                                gm_l15 = t95;
                                {
                                    for (;;) {
                                        uint64_t t96 = gm_l16;
                                        uint64_t t97 = gm_l15;
                                        uint8_t t98 = (t96 < t97);
                                        if (!t98) {
                                            goto gm_lb11;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t99 = gm_l16;
                                                    gm_l17 = t99;
                                                    void * t100 = (void *)((uint8_t *)&F.l14);
                                                    gm_t88rcucg1b7uk t101 = gm_l9;
                                                    void * t102 = gm_l0;
                                                    void * t103 = gm_l13;
                                                    gm_t88rcucg1b7uk t104 = gm_l7;
                                                    uint64_t t105 = gm_l17;
                                                    gm_t8588ma2cr9d7 t106;
                                                    GM_ST(uint8_t, (uint8_t *)&t106 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t106 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t106 + 4, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t106 + 8, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t106 + 0), ((uint8_t)0ULL));
                                                    void * t107 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t102, t103, t104, t105);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tn3r4rvlh0rsv t108;
                                                    GM_ST(void *, ((uint8_t *)&t108 + 0), t107);
                                                    gm_l18 = t108;
                                                    void * t109 = (void *)((uint8_t *)&gm_l18);
                                                    uint64_t t110 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                    gm_b16_8 t111;
                                                    GM_ST(void *, (uint8_t *)&t111, (void *)(((uint8_t *)t109 + (uintptr_t)((uint64_t)0ULL) * 8)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t111 + 8, (uintptr_t)(t110));
                                                    gm_tl874t2atnlh3 t112 = gm_l3;
                                                    void * t113 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t106, t101, t111, t112);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tftb1odc739t5 t114 = gm_f_push_d943vgp_2(t100, &(*(gm_th7vjdre624ls *)((uint8_t *)t113)));
                                                    gm_l26 = t114;
                                                    uint8_t t115 = (uint8_t)!((((uint8_t *)&gm_l26))[0] != 0);
                                                    if (!t115) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l26) + 1, gm_srci09ctgf0djoe, 258, 25);
                                                    goto gm_lb14;
                                                }
gm_lb15:;
                                                gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 258, 9);
                                            }
gm_lb14:;
                                        }
gm_lb13:;
                                        uint64_t t116 = gm_l16;
                                        uint64_t r117; bool o118 = __builtin_add_overflow(t116, ((uint64_t)1ULL), &r117);
                                        uint64_t t119 = r117;
                                        gm_l16 = t119;
                                    }
                                }
gm_lb11:;
                                {
                                    gm_t88rcucg1b7uk t120 = gm_l1;
                                    gm_b16_8 t121 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                                    gm_tl874t2atnlh3 t122 = gm_l3;
                                    gm_tmun1frmr8p8u t123;
                                    memset(&t123, 0, sizeof t123);
                                    GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)35ULL));
                                    GM_ST(gm_b16_8, ((uint8_t *)&t123 + 8), t121);
                                    void * t124 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t120, &t123, t122);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l19 = t124;
                                }
                                gm_t88rcucg1b7uk t125 = gm_l1;
                                gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                void * t127 = gm_l19;
                                gm_tl874t2atnlh3 t128 = gm_l3;
                                void * t129 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t125, t126, t127, t128);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t129;
                                goto gm_fret;
                            }
gm_lb10:;
                        }
gm_lb9:;
                        {
                            {
                                uint8_t t130 = gm_l10;
                                if (!t130) {
                                    goto gm_lb17;
                                }
                                uint64_t t131 = gm_l6;
                                uint64_t t132 = gm_l8;
                                uint8_t t133 = ((t131 == t132));
                                if (!t133) {
                                    goto gm_lb17;
                                }
                                {
                                    void * t134 = gm_l0;
                                    gm_t88rcucg1b7uk t135 = gm_l7;
                                    gm_b16_8 t136 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t134, t135);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t137 = gm_l0;
                                    gm_t88rcucg1b7uk t138 = gm_l9;
                                    gm_b16_8 t139 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t137, t138);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t6j6smj7qoctu t140;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t140 + 0), t136);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t140 + 16), t139);
                                    gm_f_format_mrlevsk((void *)&gm_l27, (void *)NULL, cx, NULL, &t140);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t141 = (uint8_t)!((((uint8_t *)&gm_l27))[0] != 0);
                                if (!t141) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l27) + 8, gm_srci09ctgf0djoe, 262, 40);
                                gm_b16_8 t142 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l27) + 8));
                                gm_b16_8 t143 = GM_LD(gm_b16_8, ((uint8_t *)&t142));
                                gm_l20 = t143;
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_b16_8 t144;
                            GM_ST(void *, (uint8_t *)&t144, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t144 + 8, (uintptr_t)(0));
                            gm_l20 = t144;
                        }
gm_lb16:;
                        {
                            void * t145 = gm_l0;
                            gm_tl874t2atnlh3 t146 = gm_l3;
                            void * t147 = gm_l0;
                            gm_t88rcucg1b7uk t148 = gm_l5;
                            gm_b16_8 t149 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t147, t148);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t150 = gm_l0;
                            gm_t88rcucg1b7uk t151 = gm_l1;
                            gm_b16_8 t152 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t150, t151);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t153 = gm_l20;
                            gm_tfeab279c16rr t154;
                            GM_ST(gm_b16_8, ((uint8_t *)&t154 + 0), t149);
                            GM_ST(gm_b16_8, ((uint8_t *)&t154 + 16), t152);
                            GM_ST(gm_b16_8, ((uint8_t *)&t154 + 32), t153);
                            gm_f_format_d0lfl1k((void *)&gm_l28, (void *)NULL, cx, NULL, &t154);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t155 = (uint8_t)!((((uint8_t *)&gm_l28))[0] != 0);
                            if (!t155) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l28) + 8, gm_srci09ctgf0djoe, 263, 20);
                            gm_b16_8 t156 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l28) + 8));
                            gm_b16_8 t157 = GM_LD(gm_b16_8, ((uint8_t *)&t156));
                            gm_b0_1 t158 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t145, t146, t157);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t159 = gm_l0;
                        void * t160 = GM_LD(void *, ((uint8_t *)t159));
                        gm_tl874t2atnlh3 t161 = gm_l3;
                        void * t162 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t160, t161);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t162;
                        goto gm_fret;
                    }
gm_lb6:;
                    {
                        void * t163 = gm_l0;
                        gm_tl874t2atnlh3 t164 = gm_l3;
                        void * t165 = gm_l0;
                        gm_t88rcucg1b7uk t166 = gm_l5;
                        gm_b16_8 t167 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t165, t166);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t168 = gm_l0;
                        gm_t88rcucg1b7uk t169 = gm_l1;
                        gm_b16_8 t170 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t168, t169);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6j6smj7qoctu t171;
                        GM_ST(gm_b16_8, ((uint8_t *)&t171 + 0), t167);
                        GM_ST(gm_b16_8, ((uint8_t *)&t171 + 16), t170);
                        gm_f_format_9rhpk5t((void *)&gm_l29, (void *)NULL, cx, NULL, &t171);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t172 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
                        if (!t172) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l29) + 8, gm_srci09ctgf0djoe, 248, 24);
                        gm_b16_8 t173 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l29) + 8));
                        gm_b16_8 t174 = GM_LD(gm_b16_8, ((uint8_t *)&t173));
                        gm_b0_1 t175 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t163, t164, t174);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t176 = gm_l0;
                    void * t177 = GM_LD(void *, ((uint8_t *)t176));
                    gm_tl874t2atnlh3 t178 = gm_l3;
                    void * t179 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t177, t178);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t179;
                    goto gm_fret;
                }
gm_lb5:;
            }
gm_lb4:;
            {
                void * t180 = gm_l0;
                gm_tl874t2atnlh3 t181 = gm_l3;
                void * t182 = gm_l0;
                gm_t88rcucg1b7uk t183 = gm_l5;
                gm_b16_8 t184 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t182, t183);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t185 = gm_l0;
                gm_t88rcucg1b7uk t186 = gm_l1;
                gm_b16_8 t187 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t185, t186);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t6j6smj7qoctu t188;
                GM_ST(gm_b16_8, ((uint8_t *)&t188 + 0), t184);
                GM_ST(gm_b16_8, ((uint8_t *)&t188 + 16), t187);
                gm_f_format_9rhpk5t((void *)&gm_l30, (void *)NULL, cx, NULL, &t188);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t189 = (uint8_t)!((((uint8_t *)&gm_l30))[0] != 0);
                if (!t189) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l30) + 8, gm_srci09ctgf0djoe, 244, 24);
                gm_b16_8 t190 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l30) + 8));
                gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)&t190));
                gm_b0_1 t192 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t180, t181, t191);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t193 = gm_l0;
            void * t194 = GM_LD(void *, ((uint8_t *)t193));
            gm_tl874t2atnlh3 t195 = gm_l3;
            void * t196 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t194, t195);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t196;
            goto gm_fret;
        }
gm_lb3:;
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
__attribute__((aligned(4))) void * gm_f_math_vector_method_ko2814s(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_math_vector_method_ko2814s F;
    void * gm_l0; /* cx */
    void * gm_l1; /* recv */
    gm_t88rcucg1b7uk gm_l2; /* vt */
    gm_b16_8 gm_l3; /* n */
    gm_b16_8 gm_l4; /* args */
    gm_tl874t2atnlh3 gm_l5; /* span */
    void * gm_l6; /* tys */
    gm_tlcm4lvu3g1a8 gm_l7; /* parts */
    uint64_t gm_l8; /* len */
    gm_t88rcucg1b7uk gm_l9; /* elem */
    void * gm_l11; /* x */
    gm_ts6oqppjh0ba3 gm_l12; /* mul */
    gm_ts6oqppjh0ba3 gm_l13; /* add */
    gm_ts6oqppjh0ba3 gm_l14; /* sub */
    void * gm_l15; /* y0 */
    void * gm_l16; /* y */
    void * gm_l17; /* tail */
    void * gm_l18; /* acc */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* i */
    void * gm_l22; /* p */
    void * gm_l23; /* a */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    gm_t2lqu8jsj511d gm_l28; /* ij */
    uint64_t gm_l29; /* i */
    uint64_t gm_l30; /* j */
    void * gm_l31; /* p */
    void * gm_l32; /* q */
    gm_t8588ma2cr9d7 gm_l33; /* op */
    uint64_t gm_l35; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l37; /* i */
    gm_t5fru0lp11n7t gm_l38; /* <temporary array> */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* i */
    gm_tn3r4rvlh0rsv gm_l43; /* <temporary array> */
    void * gm_l44; /* tail */
    void * gm_l45; /* acc */
    uint64_t gm_l46; /* <tmp> */
    uint64_t gm_l47; /* <tmp> */
    uint64_t gm_l48; /* i */
    void * gm_l49; /* e */
    void * gm_l50; /* p */
    void * gm_l51; /* a */
    void * gm_l52; /* total */
    gm_tn3r4rvlh0rsv gm_l53; /* <temporary array> */
    void * gm_l54; /* tail */
    gm_b16_8 gm_l55; /* hint */
    GM_STACK_CHECK(&F, 4889u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tb7u19loo3j87 gm_l56;
    gm_tabb710d9mq2e gm_l57;
    void * gm_l58;
    void * gm_l59;
    gm_tftb1odc739t5 gm_l60;
    gm_tftb1odc739t5 gm_l61;
    uint8_t gm_l62;
    gm_tabb710d9mq2e gm_l63;
    gm_tftb1odc739t5 gm_l64;
    gm_tabb710d9mq2e gm_l65;
    void * gm_l66;
    uint8_t gm_l67;
    gm_tabb710d9mq2e gm_l68;
    gm_tabb710d9mq2e gm_l69;
    {
        void * t43 = gm_l0;
        void * t44 = GM_LD(void *, ((uint8_t *)t43));
        void * t45 = (void *)(((uint8_t *)t44) + 8);
        gm_l6 = t45;
        void * t46 = gm_l6;
        gm_t88rcucg1b7uk t47 = gm_l2;
        gm_f_math_vector_parts_49c7865((void *)&gm_l56, t46, GM_CONV(gm_csguankko4lmhd, t47));
        uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l56))[16] != 0);
        if (t48) {
            gm_tlcm4lvu3g1a8 t49 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l56));
            gm_l7 = t49;
        } else {
            void * t50 = gm_l0;
            void * t51 = GM_LD(void *, ((uint8_t *)t50));
            gm_tl874t2atnlh3 t52 = gm_l5;
            void * t53 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t51, t52);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t53;
            goto gm_fret;
        }
        uint64_t t54 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
        gm_l8 = t54;
        gm_t88rcucg1b7uk t55 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
        gm_l9 = t55;
        gm_trqfvmjtt4sij t56;
        gm_f_list_ir0h3tc_2((void *)&t56, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t56;
        void * t57 = gm_l0;
        void * t58 = gm_l1;
        void * t59 = (void *)((uint8_t *)&F.l10);
        void * t60 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t57, t58, t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t60;
        gm_t9qkh0rsooc8d t61;
        GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)0ULL));
        gm_ts6oqppjh0ba3 t62;
        GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t62 + 1), t61);
        gm_l12 = t62;
        gm_t9qkh0rsooc8d t63;
        GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)0ULL));
        gm_ts6oqppjh0ba3 t64;
        GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 1), t63);
        gm_l13 = t64;
        gm_t9qkh0rsooc8d t65;
        GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)0ULL));
        gm_ts6oqppjh0ba3 t66;
        GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)1ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t66 + 1), t65);
        gm_l14 = t66;
        {
            {
                {
                    {
                        {
                            {
                                gm_b16_8 t67 = gm_l3;
                                gm_b16_8 t68;
                                GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sg1h22ve4uqmq));
                                GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(3));
                                uint8_t t69 = (gm_eq0iqiubfm7e(((uint8_t *)&t67), ((uint8_t *)&t68)));
                                if (!t69) {
                                    goto gm_lb4;
                                }
                                goto gm_lb3;
                            }
gm_lb4:;
                            {
                                gm_b16_8 t70 = gm_l3;
                                gm_b16_8 t71;
                                GM_ST(void *, (uint8_t *)&t71, (void *)(gm_sgvnpogt67see));
                                GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(5));
                                uint8_t t72 = (gm_eq0iqiubfm7e(((uint8_t *)&t70), ((uint8_t *)&t71)));
                                if (!t72) {
                                    goto gm_lb5;
                                }
                                goto gm_lb3;
                            }
gm_lb5:;
                            {
                                gm_b16_8 t73 = gm_l3;
                                gm_b16_8 t74;
                                GM_ST(void *, (uint8_t *)&t74, (void *)(gm_sm3o0uerjumpm));
                                GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(3));
                                uint8_t t75 = (gm_eq0iqiubfm7e(((uint8_t *)&t73), ((uint8_t *)&t74)));
                                if (!t75) {
                                    goto gm_lb6;
                                }
                                goto gm_lb3;
                            }
gm_lb6:;
                            {
                                gm_b16_8 t76 = gm_l3;
                                gm_b16_8 t77;
                                GM_ST(void *, (uint8_t *)&t77, (void *)(gm_s2mtoab140jp6));
                                GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(3));
                                uint8_t t78 = (gm_eq0iqiubfm7e(((uint8_t *)&t76), ((uint8_t *)&t77)));
                                if (!t78) {
                                    goto gm_lb7;
                                }
                                goto gm_lb3;
                            }
gm_lb7:;
                            goto gm_lb2;
                        }
gm_lb3:;
                        void * t79 = gm_l0;
                        gm_b16_8 t80 = gm_l4;
                        gm_b16_8 t81 = gm_l3;
                        gm_tl874t2atnlh3 t82 = gm_l5;
                        uint8_t t83 = gm_f_arity_vmamjfj((void *)NULL, cx, NULL, t79, t80, ((uint64_t)1ULL), t81, t82);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t84 = (uint8_t)!t83;
                        if (t84) {
                            void * t85 = gm_l0;
                            void * t86 = GM_LD(void *, ((uint8_t *)t85));
                            gm_tl874t2atnlh3 t87 = gm_l5;
                            void * t88 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t86, t87);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t88;
                            goto gm_fret;
                        }
                        void * t89 = gm_l0;
                        gm_b16_8 t90 = gm_l4;
                        gm_t88rcucg1b7uk t91 = gm_l2;
                        gm_tl874t2atnlh3 t92 = gm_l5;
                        void * t93 = gm_f_value_arg_i5l23i1((void *)NULL, cx, NULL, t89, t90, ((uint64_t)0ULL), t91, t92);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l15 = t93;
                        void * t94 = gm_l0;
                        void * t95 = gm_l15;
                        void * t96 = (void *)((uint8_t *)&F.l10);
                        void * t97 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t94, t95, t96);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l16 = t97;
                        {
                            {
                                gm_b16_8 t98 = gm_l3;
                                gm_b16_8 t99;
                                GM_ST(void *, (uint8_t *)&t99, (void *)(gm_sgvnpogt67see));
                                GM_ST(uintptr_t, (uint8_t *)&t99 + 8, (uintptr_t)(5));
                                uint8_t t100 = (gm_eq0iqiubfm7e(((uint8_t *)&t98), ((uint8_t *)&t99)));
                                if (!t100) {
                                    goto gm_lb9;
                                }
                                uint64_t t101 = gm_l8;
                                uint8_t t102 = (!(t101 == ((uint64_t)3ULL)));
                                if (!t102) {
                                    goto gm_lb9;
                                }
                                {
                                    void * t103 = gm_l0;
                                    gm_tl874t2atnlh3 t104 = gm_l5;
                                    void * t105 = gm_l0;
                                    gm_t88rcucg1b7uk t106 = gm_l2;
                                    gm_b16_8 t107 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t105, t106);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t108 = gm_l8;
                                    gm_t3877pk7lv748 t109;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t109 + 0), t107);
                                    GM_ST(uint64_t, ((uint8_t *)&t109 + 16), t108);
                                    gm_f_format_c8fgv1v((void *)&gm_l57, (void *)NULL, cx, NULL, &t109);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t110 = (uint8_t)!((((uint8_t *)&gm_l57))[0] != 0);
                                    if (!t110) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l57) + 8, gm_srci09ctgf0djoe, 169, 32);
                                    gm_b16_8 t111 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l57) + 8));
                                    gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)&t111));
                                    gm_b0_1 t113 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t103, t104, t112);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                void * t114 = gm_l0;
                                void * t115 = GM_LD(void *, ((uint8_t *)t114));
                                gm_tl874t2atnlh3 t116 = gm_l5;
                                void * t117 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t115, t116);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t117;
                                goto gm_fret;
                            }
gm_lb9:;
                        }
gm_lb8:;
                    }
                    {
                        void * t118 = gm_l0;
                        void * t119 = GM_LD(void *, ((uint8_t *)t118));
                        gm_tl874t2atnlh3 t120 = gm_l5;
                        void * t121 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t119, t120);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l17 = t121;
                        gm_b16_8 t122 = gm_l3;
                        gm_b16_8 t123;
                        GM_ST(void *, (uint8_t *)&t123, (void *)(gm_sg1h22ve4uqmq));
                        GM_ST(uintptr_t, (uint8_t *)&t123 + 8, (uintptr_t)(3));
                        uint8_t t124 = (gm_eq0iqiubfm7e(((uint8_t *)&t122), ((uint8_t *)&t123)));
                        if (t124) {
                            gm_l18 = ((void *)0);
                            gm_l20 = ((uint64_t)0ULL);
                            uint64_t t125 = gm_l8;
                            gm_l19 = t125;
                            {
                                for (;;) {
                                    uint64_t t126 = gm_l20;
                                    uint64_t t127 = gm_l19;
                                    uint8_t t128 = (t126 < t127);
                                    if (!t128) {
                                        goto gm_lb10;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t129 = gm_l20;
                                                gm_l21 = t129;
                                                void * t130 = gm_l0;
                                                gm_ts6oqppjh0ba3 t131 = gm_l12;
                                                void * t132 = gm_l0;
                                                void * t133 = gm_l11;
                                                gm_t88rcucg1b7uk t134 = gm_l9;
                                                uint64_t t135 = gm_l21;
                                                void * t136 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t132, t133, t134, t135);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t137 = gm_l0;
                                                void * t138 = gm_l16;
                                                gm_t88rcucg1b7uk t139 = gm_l9;
                                                uint64_t t140 = gm_l21;
                                                void * t141 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t137, t138, t139, t140);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tl874t2atnlh3 t142 = gm_l5;
                                                void * t143 = gm_f_arith_op_hsstk43((void *)NULL, cx, NULL, t130, t131, t136, t141, t142);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l22 = t143;
                                                {
                                                    {
                                                        uint8_t t144 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l18)) != 0);
                                                        if (!t144) {
                                                            goto gm_lb16;
                                                        }
                                                        void * t145 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                                        gm_l23 = t145;
                                                        void * t146 = gm_l0;
                                                        gm_ts6oqppjh0ba3 t147 = gm_l13;
                                                        void * t148 = gm_l23;
                                                        void * t149 = gm_l22;
                                                        gm_tl874t2atnlh3 t150 = gm_l5;
                                                        void * t151 = gm_f_arith_op_hsstk43((void *)NULL, cx, NULL, t146, t147, t148, t149, t150);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l58 = t151;
                                                        goto gm_lb15;
                                                    }
gm_lb16:;
                                                    void * t152 = gm_l22;
                                                    gm_l58 = t152;
                                                }
gm_lb15:;
                                                void * t153 = gm_l58;
                                                gm_l18 = t153;
                                                goto gm_lb13;
                                            }
gm_lb14:;
                                            gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 175, 17);
                                        }
gm_lb13:;
                                    }
gm_lb12:;
                                    uint64_t t154 = gm_l20;
                                    uint64_t r155; bool o156 = __builtin_add_overflow(t154, ((uint64_t)1ULL), &r155);
                                    uint64_t t157 = r155;
                                    gm_l20 = t157;
                                }
                            }
gm_lb10:;
                            uint8_t t158 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l18)) != 0);
                            if (t158) {
                                void * t159 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                gm_l59 = t159;
                            } else {
                                void * t160 = gm_l0;
                                void * t161 = GM_LD(void *, ((uint8_t *)t160));
                                gm_tl874t2atnlh3 t162 = gm_l5;
                                void * t163 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t161, t162);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t163;
                                goto gm_fret;
                            }
                            void * t164 = gm_l59;
                            gm_l17 = t164;
                        } else {
                            gm_b16_8 t165 = gm_l3;
                            gm_b16_8 t166;
                            GM_ST(void *, (uint8_t *)&t166, (void *)(gm_sgvnpogt67see));
                            GM_ST(uintptr_t, (uint8_t *)&t166 + 8, (uintptr_t)(5));
                            uint8_t t167 = (gm_eq0iqiubfm7e(((uint8_t *)&t165), ((uint8_t *)&t166)));
                            if (t167) {
                                {
                                    gm_trqfvmjtt4sij t168;
                                    gm_f_list_vp1djv1_2((void *)&t168, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l24 = t168;
                                }
                                {
                                    gm_t2lqu8jsj511d t169;
                                    GM_ST(uint64_t, ((uint8_t *)&t169 + 0), ((uint64_t)1ULL));
                                    GM_ST(uint64_t, ((uint8_t *)&t169 + 8), ((uint64_t)2ULL));
                                    gm_t2lqu8jsj511d t170;
                                    GM_ST(uint64_t, ((uint8_t *)&t170 + 0), ((uint64_t)2ULL));
                                    GM_ST(uint64_t, ((uint8_t *)&t170 + 8), ((uint64_t)0ULL));
                                    gm_t2lqu8jsj511d t171;
                                    GM_ST(uint64_t, ((uint8_t *)&t171 + 0), ((uint64_t)0ULL));
                                    GM_ST(uint64_t, ((uint8_t *)&t171 + 8), ((uint64_t)1ULL));
                                    gm_t8o2b5qnbhu2s t172;
                                    GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&t172 + 0), t169);
                                    GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&t172 + 16), t170);
                                    GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&t172 + 32), t171);
                                    F.l25 = t172;
                                }
                                void * t173 = (void *)((uint8_t *)&F.l25);
                                uint64_t t174 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t175;
                                GM_ST(void *, (uint8_t *)&t175, (void *)(((uint8_t *)t173 + (uintptr_t)((uint64_t)0ULL) * 16)));
                                GM_ST(uintptr_t, (uint8_t *)&t175 + 8, (uintptr_t)(t174));
                                gm_l26 = t175;
                                gm_l27 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t176 = gm_l27;
                                        uint64_t t177 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                        uint8_t t178 = (t176 < t177);
                                        if (!t178) {
                                            goto gm_lb17;
                                        }
                                        {
                                            void * t179 = GM_LD(void *, ((uint8_t *)&gm_l26));
                                            uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                            uint64_t t181 = gm_l27;
                                            {
                                                {
                                                    gm_t2lqu8jsj511d t182 = GM_LD(gm_t2lqu8jsj511d, (((uint8_t *)t179) + (uintptr_t)t181 * 16));
                                                    gm_l28 = t182;
                                                    uint64_t t183 = GM_LD(uint64_t, ((uint8_t *)&gm_l28));
                                                    gm_l29 = t183;
                                                    uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                    gm_l30 = t184;
                                                    void * t185 = gm_l0;
                                                    gm_ts6oqppjh0ba3 t186 = gm_l12;
                                                    void * t187 = gm_l0;
                                                    void * t188 = gm_l11;
                                                    gm_t88rcucg1b7uk t189 = gm_l9;
                                                    uint64_t t190 = gm_l29;
                                                    void * t191 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t187, t188, t189, t190);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    void * t192 = gm_l0;
                                                    void * t193 = gm_l16;
                                                    gm_t88rcucg1b7uk t194 = gm_l9;
                                                    uint64_t t195 = gm_l30;
                                                    void * t196 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t192, t193, t194, t195);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tl874t2atnlh3 t197 = gm_l5;
                                                    void * t198 = gm_f_arith_op_hsstk43((void *)NULL, cx, NULL, t185, t186, t191, t196, t197);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l31 = t198;
                                                    void * t199 = gm_l0;
                                                    gm_ts6oqppjh0ba3 t200 = gm_l12;
                                                    void * t201 = gm_l0;
                                                    void * t202 = gm_l11;
                                                    gm_t88rcucg1b7uk t203 = gm_l9;
                                                    uint64_t t204 = gm_l30;
                                                    void * t205 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t201, t202, t203, t204);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    void * t206 = gm_l0;
                                                    void * t207 = gm_l16;
                                                    gm_t88rcucg1b7uk t208 = gm_l9;
                                                    uint64_t t209 = gm_l29;
                                                    void * t210 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t206, t207, t208, t209);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tl874t2atnlh3 t211 = gm_l5;
                                                    void * t212 = gm_f_arith_op_hsstk43((void *)NULL, cx, NULL, t199, t200, t205, t210, t211);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l32 = t212;
                                                    void * t213 = (void *)((uint8_t *)&F.l24);
                                                    void * t214 = gm_l0;
                                                    gm_ts6oqppjh0ba3 t215 = gm_l14;
                                                    void * t216 = gm_l31;
                                                    void * t217 = gm_l32;
                                                    gm_tl874t2atnlh3 t218 = gm_l5;
                                                    void * t219 = gm_f_arith_op_hsstk43((void *)NULL, cx, NULL, t214, t215, t216, t217, t218);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tftb1odc739t5 t220 = gm_f_push_d943vgp_2(t213, &(*(gm_th7vjdre624ls *)((uint8_t *)t219)));
                                                    gm_l60 = t220;
                                                    uint8_t t221 = (uint8_t)!((((uint8_t *)&gm_l60))[0] != 0);
                                                    if (!t221) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l60) + 1, gm_srci09ctgf0djoe, 187, 21);
                                                    goto gm_lb20;
                                                }
gm_lb21:;
                                                gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 182, 17);
                                            }
gm_lb20:;
                                        }
gm_lb19:;
                                        uint64_t t222 = gm_l27;
                                        uint64_t r223; bool o224 = __builtin_add_overflow(t222, ((uint64_t)1ULL), &r223);
                                        uint64_t t225 = r223;
                                        gm_l27 = t225;
                                    }
                                }
gm_lb17:;
                                {
                                    gm_t88rcucg1b7uk t226 = gm_l2;
                                    gm_b16_8 t227 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
                                    gm_tl874t2atnlh3 t228 = gm_l5;
                                    gm_tmun1frmr8p8u t229;
                                    memset(&t229, 0, sizeof t229);
                                    GM_ST(uint8_t, ((uint8_t *)&t229 + 0), ((uint8_t)35ULL));
                                    GM_ST(gm_b16_8, ((uint8_t *)&t229 + 8), t227);
                                    void * t230 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t226, &t229, t228);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l17 = t230;
                                }
                            } else {
                                gm_b16_8 t231 = gm_l3;
                                gm_b16_8 t232;
                                GM_ST(void *, (uint8_t *)&t232, (void *)(gm_sm3o0uerjumpm));
                                GM_ST(uintptr_t, (uint8_t *)&t232 + 8, (uintptr_t)(3));
                                uint8_t t233 = (gm_eq0iqiubfm7e(((uint8_t *)&t231), ((uint8_t *)&t232)));
                                if (t233) {
                                    gm_t8588ma2cr9d7 t234;
                                    GM_ST(uint8_t, (uint8_t *)&t234 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t234 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t234 + 4, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t234 + 8, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t234 + 0), ((uint8_t)17ULL));
                                    gm_l33 = t234;
                                } else {
                                    gm_t8588ma2cr9d7 t235;
                                    GM_ST(uint8_t, (uint8_t *)&t235 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t235 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t235 + 4, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t235 + 8, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t235 + 0), ((uint8_t)18ULL));
                                    gm_l33 = t235;
                                }
                                {
                                    gm_trqfvmjtt4sij t236;
                                    gm_f_list_vp1djv1_2((void *)&t236, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l34 = t236;
                                }
                                gm_l36 = ((uint64_t)0ULL);
                                uint64_t t237 = gm_l8;
                                gm_l35 = t237;
                                {
                                    for (;;) {
                                        uint64_t t238 = gm_l36;
                                        uint64_t t239 = gm_l35;
                                        uint8_t t240 = (t238 < t239);
                                        if (!t240) {
                                            goto gm_lb22;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t241 = gm_l36;
                                                    gm_l37 = t241;
                                                    void * t242 = (void *)((uint8_t *)&F.l34);
                                                    gm_t8588ma2cr9d7 t243 = gm_l33;
                                                    gm_t88rcucg1b7uk t244 = gm_l9;
                                                    void * t245 = gm_l0;
                                                    void * t246 = gm_l11;
                                                    gm_t88rcucg1b7uk t247 = gm_l9;
                                                    uint64_t t248 = gm_l37;
                                                    void * t249 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t245, t246, t247, t248);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    void * t250 = gm_l0;
                                                    void * t251 = gm_l16;
                                                    gm_t88rcucg1b7uk t252 = gm_l9;
                                                    uint64_t t253 = gm_l37;
                                                    void * t254 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t250, t251, t252, t253);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_t5fru0lp11n7t t255;
                                                    GM_ST(void *, ((uint8_t *)&t255 + 0), t249);
                                                    GM_ST(void *, ((uint8_t *)&t255 + 8), t254);
                                                    gm_l38 = t255;
                                                    void * t256 = (void *)((uint8_t *)&gm_l38);
                                                    uint64_t t257 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                    gm_b16_8 t258;
                                                    GM_ST(void *, (uint8_t *)&t258, (void *)(((uint8_t *)t256 + (uintptr_t)((uint64_t)0ULL) * 8)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t258 + 8, (uintptr_t)(t257));
                                                    gm_tl874t2atnlh3 t259 = gm_l5;
                                                    void * t260 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t243, t244, t258, t259);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tftb1odc739t5 t261 = gm_f_push_d943vgp_2(t242, &(*(gm_th7vjdre624ls *)((uint8_t *)t260)));
                                                    gm_l61 = t261;
                                                    uint8_t t262 = (uint8_t)!((((uint8_t *)&gm_l61))[0] != 0);
                                                    if (!t262) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l61) + 1, gm_srci09ctgf0djoe, 193, 35);
                                                    goto gm_lb25;
                                                }
gm_lb26:;
                                                gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 193, 17);
                                            }
gm_lb25:;
                                        }
gm_lb24:;
                                        uint64_t t263 = gm_l36;
                                        uint64_t r264; bool o265 = __builtin_add_overflow(t263, ((uint64_t)1ULL), &r264);
                                        uint64_t t266 = r264;
                                        gm_l36 = t266;
                                    }
                                }
gm_lb22:;
                                {
                                    gm_t88rcucg1b7uk t267 = gm_l2;
                                    gm_b16_8 t268 = GM_LD(gm_b16_8, ((uint8_t *)&F.l34));
                                    gm_tl874t2atnlh3 t269 = gm_l5;
                                    gm_tmun1frmr8p8u t270;
                                    memset(&t270, 0, sizeof t270);
                                    GM_ST(uint8_t, ((uint8_t *)&t270 + 0), ((uint8_t)35ULL));
                                    GM_ST(gm_b16_8, ((uint8_t *)&t270 + 8), t268);
                                    void * t271 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t267, &t270, t269);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l17 = t271;
                                }
                            }
                        }
                    }
                    {
                        void * t272 = gm_l17;
                        gm_t88rcucg1b7uk t273 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t272));
                        gm_b16_8 t274 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                        void * t275 = gm_l17;
                        gm_tl874t2atnlh3 t276 = gm_l5;
                        void * t277 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t273, t274, t275, t276);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t277;
                        goto gm_fret;
                    }
                }
gm_lb2:;
            }
            {
                {
                    gm_b16_8 t278 = gm_l3;
                    gm_b16_8 t279;
                    GM_ST(void *, (uint8_t *)&t279, (void *)(gm_sbl3pbs9195ho));
                    GM_ST(uintptr_t, (uint8_t *)&t279 + 8, (uintptr_t)(3));
                    uint8_t t280 = (gm_eq0iqiubfm7e(((uint8_t *)&t278), ((uint8_t *)&t279)));
                    if (!t280) {
                        goto gm_lb27;
                    }
                    void * t281 = gm_l0;
                    gm_b16_8 t282 = gm_l4;
                    gm_b16_8 t283 = gm_l3;
                    gm_tl874t2atnlh3 t284 = gm_l5;
                    uint8_t t285 = gm_f_arity_vmamjfj((void *)NULL, cx, NULL, t281, t282, ((uint64_t)0ULL), t283, t284);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t286 = (uint8_t)!t285;
                    if (t286) {
                        void * t287 = gm_l0;
                        void * t288 = GM_LD(void *, ((uint8_t *)t287));
                        gm_tl874t2atnlh3 t289 = gm_l5;
                        void * t290 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t288, t289);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t290;
                        goto gm_fret;
                    }
                    void * t291 = gm_l6;
                    gm_t88rcucg1b7uk t292 = gm_l9;
                    uint8_t t293 = gm_f_is_signed_integer_s66djm7(t291, GM_CONV(gm_csguankko4lmhd, t292));
                    if (t293) {
                        gm_l62 = ((uint8_t)1);
                    } else {
                        void * t294 = gm_l6;
                        gm_t88rcucg1b7uk t295 = gm_l9;
                        uint8_t t296 = gm_f_is_float_3jk89qu(t294, GM_CONV(gm_csguankko4lmhd, t295));
                        gm_l62 = t296;
                    }
                    uint8_t t297 = gm_l62;
                    uint8_t t298 = (uint8_t)!t297;
                    if (t298) {
                        void * t299 = gm_l0;
                        gm_tl874t2atnlh3 t300 = gm_l5;
                        void * t301 = gm_l0;
                        gm_t88rcucg1b7uk t302 = gm_l9;
                        gm_b16_8 t303 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t301, t302);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t304;
                        GM_ST(gm_b16_8, ((uint8_t *)&t304 + 0), t303);
                        gm_f_format_gmfdekn((void *)&gm_l63, (void *)NULL, cx, NULL, t304);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t305 = (uint8_t)!((((uint8_t *)&gm_l63))[0] != 0);
                        if (!t305) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l63) + 8, gm_srci09ctgf0djoe, 201, 32);
                        gm_b16_8 t306 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l63) + 8));
                        gm_b16_8 t307 = GM_LD(gm_b16_8, ((uint8_t *)&t306));
                        gm_b0_1 t308 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t299, t300, t307);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t309 = gm_l0;
                        void * t310 = GM_LD(void *, ((uint8_t *)t309));
                        gm_tl874t2atnlh3 t311 = gm_l5;
                        void * t312 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t310, t311);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t312;
                        goto gm_fret;
                    }
                    {
                        gm_trqfvmjtt4sij t313;
                        gm_f_list_vp1djv1_2((void *)&t313, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l39 = t313;
                    }
                    gm_l41 = ((uint64_t)0ULL);
                    uint64_t t314 = gm_l8;
                    gm_l40 = t314;
                    {
                        for (;;) {
                            uint64_t t315 = gm_l41;
                            uint64_t t316 = gm_l40;
                            uint8_t t317 = (t315 < t316);
                            if (!t317) {
                                goto gm_lb28;
                            }
                            {
                                {
                                    {
                                        uint64_t t318 = gm_l41;
                                        gm_l42 = t318;
                                        void * t319 = (void *)((uint8_t *)&F.l39);
                                        gm_t88rcucg1b7uk t320 = gm_l9;
                                        void * t321 = gm_l0;
                                        void * t322 = gm_l11;
                                        gm_t88rcucg1b7uk t323 = gm_l9;
                                        uint64_t t324 = gm_l42;
                                        gm_t8588ma2cr9d7 t325;
                                        GM_ST(uint8_t, (uint8_t *)&t325 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t325 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t325 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t325 + 8, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t325 + 0), ((uint8_t)20ULL));
                                        void * t326 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t321, t322, t323, t324);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tn3r4rvlh0rsv t327;
                                        GM_ST(void *, ((uint8_t *)&t327 + 0), t326);
                                        gm_l43 = t327;
                                        void * t328 = (void *)((uint8_t *)&gm_l43);
                                        uint64_t t329 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                        gm_b16_8 t330;
                                        GM_ST(void *, (uint8_t *)&t330, (void *)(((uint8_t *)t328 + (uintptr_t)((uint64_t)0ULL) * 8)));
                                        GM_ST(uintptr_t, (uint8_t *)&t330 + 8, (uintptr_t)(t329));
                                        gm_tl874t2atnlh3 t331 = gm_l5;
                                        void * t332 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t325, t320, t330, t331);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tftb1odc739t5 t333 = gm_f_push_d943vgp_2(t319, &(*(gm_th7vjdre624ls *)((uint8_t *)t332)));
                                        gm_l64 = t333;
                                        uint8_t t334 = (uint8_t)!((((uint8_t *)&gm_l64))[0] != 0);
                                        if (!t334) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l64) + 1, gm_srci09ctgf0djoe, 205, 31);
                                        goto gm_lb31;
                                    }
gm_lb32:;
                                    gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 205, 13);
                                }
gm_lb31:;
                            }
gm_lb30:;
                            uint64_t t335 = gm_l41;
                            uint64_t r336; bool o337 = __builtin_add_overflow(t335, ((uint64_t)1ULL), &r336);
                            uint64_t t338 = r336;
                            gm_l41 = t338;
                        }
                    }
gm_lb28:;
                    {
                        gm_t88rcucg1b7uk t339 = gm_l2;
                        gm_b16_8 t340 = GM_LD(gm_b16_8, ((uint8_t *)&F.l39));
                        gm_tl874t2atnlh3 t341 = gm_l5;
                        gm_tmun1frmr8p8u t342;
                        memset(&t342, 0, sizeof t342);
                        GM_ST(uint8_t, ((uint8_t *)&t342 + 0), ((uint8_t)35ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t342 + 8), t340);
                        void * t343 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t339, &t342, t341);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l44 = t343;
                    }
                    gm_t88rcucg1b7uk t344 = gm_l2;
                    gm_b16_8 t345 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                    void * t346 = gm_l44;
                    gm_tl874t2atnlh3 t347 = gm_l5;
                    void * t348 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t344, t345, t346, t347);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t348;
                    goto gm_fret;
                }
gm_lb27:;
            }
            {
                {
                    gm_b16_8 t349 = gm_l3;
                    gm_b16_8 t350;
                    GM_ST(void *, (uint8_t *)&t350, (void *)(gm_s6fdn1h3c830p));
                    GM_ST(uintptr_t, (uint8_t *)&t350 + 8, (uintptr_t)(4));
                    uint8_t t351 = (gm_eq0iqiubfm7e(((uint8_t *)&t349), ((uint8_t *)&t350)));
                    if (!t351) {
                        goto gm_lb33;
                    }
                    void * t352 = gm_l0;
                    gm_b16_8 t353 = gm_l4;
                    gm_b16_8 t354 = gm_l3;
                    gm_tl874t2atnlh3 t355 = gm_l5;
                    uint8_t t356 = gm_f_arity_vmamjfj((void *)NULL, cx, NULL, t352, t353, ((uint64_t)0ULL), t354, t355);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t357 = (uint8_t)!t356;
                    if (t357) {
                        void * t358 = gm_l0;
                        void * t359 = GM_LD(void *, ((uint8_t *)t358));
                        gm_tl874t2atnlh3 t360 = gm_l5;
                        void * t361 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t359, t360);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t361;
                        goto gm_fret;
                    }
                    void * t362 = gm_l6;
                    gm_t88rcucg1b7uk t363 = gm_l9;
                    uint8_t t364 = gm_f_is_float_3jk89qu(t362, GM_CONV(gm_csguankko4lmhd, t363));
                    uint8_t t365 = (uint8_t)!t364;
                    if (t365) {
                        void * t366 = gm_l0;
                        gm_tl874t2atnlh3 t367 = gm_l5;
                        void * t368 = gm_l0;
                        gm_t88rcucg1b7uk t369 = gm_l9;
                        gm_b16_8 t370 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t368, t369);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t371;
                        GM_ST(gm_b16_8, ((uint8_t *)&t371 + 0), t370);
                        gm_f_format_mcgdakk((void *)&gm_l65, (void *)NULL, cx, NULL, t371);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t372 = (uint8_t)!((((uint8_t *)&gm_l65))[0] != 0);
                        if (!t372) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l65) + 8, gm_srci09ctgf0djoe, 212, 32);
                        gm_b16_8 t373 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l65) + 8));
                        gm_b16_8 t374 = GM_LD(gm_b16_8, ((uint8_t *)&t373));
                        gm_b0_1 t375 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t366, t367, t374);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t376 = gm_l0;
                        void * t377 = GM_LD(void *, ((uint8_t *)t376));
                        gm_tl874t2atnlh3 t378 = gm_l5;
                        void * t379 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t377, t378);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t379;
                        goto gm_fret;
                    }
                    gm_l45 = ((void *)0);
                    gm_l47 = ((uint64_t)0ULL);
                    uint64_t t380 = gm_l8;
                    gm_l46 = t380;
                    {
                        for (;;) {
                            uint64_t t381 = gm_l47;
                            uint64_t t382 = gm_l46;
                            uint8_t t383 = (t381 < t382);
                            if (!t383) {
                                goto gm_lb34;
                            }
                            {
                                {
                                    {
                                        uint64_t t384 = gm_l47;
                                        gm_l48 = t384;
                                        void * t385 = gm_l0;
                                        void * t386 = gm_l11;
                                        gm_t88rcucg1b7uk t387 = gm_l9;
                                        uint64_t t388 = gm_l48;
                                        void * t389 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t385, t386, t387, t388);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l49 = t389;
                                        void * t390 = gm_l0;
                                        gm_ts6oqppjh0ba3 t391 = gm_l12;
                                        void * t392 = gm_l49;
                                        void * t393 = gm_l49;
                                        gm_tl874t2atnlh3 t394 = gm_l5;
                                        void * t395 = gm_f_arith_op_hsstk43((void *)NULL, cx, NULL, t390, t391, t392, t393, t394);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l50 = t395;
                                        {
                                            {
                                                uint8_t t396 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l45)) != 0);
                                                if (!t396) {
                                                    goto gm_lb40;
                                                }
                                                void * t397 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                                gm_l51 = t397;
                                                void * t398 = gm_l0;
                                                gm_ts6oqppjh0ba3 t399 = gm_l13;
                                                void * t400 = gm_l51;
                                                void * t401 = gm_l50;
                                                gm_tl874t2atnlh3 t402 = gm_l5;
                                                void * t403 = gm_f_arith_op_hsstk43((void *)NULL, cx, NULL, t398, t399, t400, t401, t402);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l66 = t403;
                                                goto gm_lb39;
                                            }
gm_lb40:;
                                            void * t404 = gm_l50;
                                            gm_l66 = t404;
                                        }
gm_lb39:;
                                        void * t405 = gm_l66;
                                        gm_l45 = t405;
                                        goto gm_lb37;
                                    }
gm_lb38:;
                                    gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 216, 13);
                                }
gm_lb37:;
                            }
gm_lb36:;
                            uint64_t t406 = gm_l47;
                            uint64_t r407; bool o408 = __builtin_add_overflow(t406, ((uint64_t)1ULL), &r407);
                            uint64_t t409 = r407;
                            gm_l47 = t409;
                        }
                    }
gm_lb34:;
                    uint8_t t410 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l45)) != 0);
                    if (t410) {
                        void * t411 = GM_LD(void *, ((uint8_t *)&gm_l45));
                        gm_l52 = t411;
                    } else {
                        void * t412 = gm_l0;
                        void * t413 = GM_LD(void *, ((uint8_t *)t412));
                        gm_tl874t2atnlh3 t414 = gm_l5;
                        void * t415 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t413, t414);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t415;
                        goto gm_fret;
                    }
                    gm_t88rcucg1b7uk t416 = gm_l9;
                    void * t417 = gm_l52;
                    gm_tn3r4rvlh0rsv t418;
                    GM_ST(void *, ((uint8_t *)&t418 + 0), t417);
                    gm_t8588ma2cr9d7 t419;
                    GM_ST(uint8_t, (uint8_t *)&t419 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t419 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t419 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t419 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t419 + 0), ((uint8_t)27ULL));
                    gm_l53 = t418;
                    void * t420 = (void *)((uint8_t *)&gm_l53);
                    uint64_t t421 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t422;
                    GM_ST(void *, (uint8_t *)&t422, (void *)(((uint8_t *)t420 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t422 + 8, (uintptr_t)(t421));
                    gm_tl874t2atnlh3 t423 = gm_l5;
                    void * t424 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t419, t416, t422, t423);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l54 = t424;
                    void * t425 = gm_l54;
                    gm_t88rcucg1b7uk t426 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t425));
                    gm_b16_8 t427 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                    void * t428 = gm_l54;
                    gm_tl874t2atnlh3 t429 = gm_l5;
                    void * t430 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t426, t427, t428, t429);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t430;
                    goto gm_fret;
                }
gm_lb33:;
            }
            {
                {
                    goto gm_lb1;
                }
gm_lb41:;
                gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 163, 5);
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t431 = gm_l3;
        gm_tlg1vmfbpbvtq t432 = GM_LD(gm_tlg1vmfbpbvtq, ((uint8_t *)gm_cukabrstocl));
        uint8_t t433 = 0;
        for (uintptr_t i = 0; i < (uintptr_t)(27); i++) if (gm_eq0iqiubfm7e(((uint8_t *)&t432) + i * 16, ((uint8_t *)&t431))) { t433 = 1; break; }
        uint8_t t434 = (uint8_t)(t433);
        if (t434) {
            gm_l67 = ((uint8_t)1);
        } else {
            gm_b16_8 t435 = gm_l3;
            gm_b16_8 t436;
            GM_ST(void *, (uint8_t *)&t436, (void *)(gm_sbb1ri5er9djq));
            GM_ST(uintptr_t, (uint8_t *)&t436 + 8, (uintptr_t)(3));
            gm_b16_8 t437;
            GM_ST(void *, (uint8_t *)&t437, (void *)(gm_snivf25e5fme8));
            GM_ST(uintptr_t, (uint8_t *)&t437 + 8, (uintptr_t)(5));
            gm_b16_8 t438;
            GM_ST(void *, (uint8_t *)&t438, (void *)(gm_s4pmpk07ugvq6));
            GM_ST(uintptr_t, (uint8_t *)&t438 + 8, (uintptr_t)(4));
            gm_tfeab279c16rr t439;
            GM_ST(gm_b16_8, ((uint8_t *)&t439 + 0), t436);
            GM_ST(gm_b16_8, ((uint8_t *)&t439 + 16), t437);
            GM_ST(gm_b16_8, ((uint8_t *)&t439 + 32), t438);
            uint8_t t440 = 0;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t439) + 0, ((uint8_t *)&t435))) t440 = 1;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t439) + 16, ((uint8_t *)&t435))) t440 = 1;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t439) + 32, ((uint8_t *)&t435))) t440 = 1;
            uint8_t t441 = (uint8_t)(t440);
            gm_l67 = t441;
        }
        uint8_t t442 = gm_l67;
        if (t442) {
            gm_b16_8 t443 = gm_l3;
            gm_tnpifv20irnph t444;
            GM_ST(gm_b16_8, ((uint8_t *)&t444 + 0), t443);
            gm_f_format_86pfrlj((void *)&gm_l68, (void *)NULL, cx, NULL, t444);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t445 = (uint8_t)!((((uint8_t *)&gm_l68))[0] != 0);
            if (!t445) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l68) + 8, gm_srci09ctgf0djoe, 228, 9);
            gm_b16_8 t446 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l68) + 8));
            gm_b16_8 t447 = GM_LD(gm_b16_8, ((uint8_t *)&t446));
            gm_l55 = t447;
        } else {
            gm_b16_8 t448;
            GM_ST(void *, (uint8_t *)&t448, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t448 + 8, (uintptr_t)(0));
            gm_l55 = t448;
        }
        void * t449 = gm_l0;
        gm_tl874t2atnlh3 t450 = gm_l5;
        gm_b16_8 t451 = gm_l3;
        gm_b16_8 t452 = gm_l55;
        gm_t6j6smj7qoctu t453;
        GM_ST(gm_b16_8, ((uint8_t *)&t453 + 0), t451);
        GM_ST(gm_b16_8, ((uint8_t *)&t453 + 16), t452);
        gm_f_format_iepqo20((void *)&gm_l69, (void *)NULL, cx, NULL, &t453);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t454 = (uint8_t)!((((uint8_t *)&gm_l69))[0] != 0);
        if (!t454) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l69) + 8, gm_srci09ctgf0djoe, 232, 20);
        gm_b16_8 t455 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l69) + 8));
        gm_b16_8 t456 = GM_LD(gm_b16_8, ((uint8_t *)&t455));
        gm_b0_1 t457 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t449, t450, t456);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t458 = gm_l0;
        void * t459 = GM_LD(void *, ((uint8_t *)t458));
        gm_tl874t2atnlh3 t460 = gm_l5;
        void * t461 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t459, t460);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t461;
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
extern __attribute__((aligned(4))) uint8_t gm_f_plain_ammlio2(void * a0, gm_csguankko4lmhd a1);
