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
typedef struct gm_cs32e03j420uj1 { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_cs32e03j420uj1;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint8_t a[40]; } gm_t6kvj62qe5fp2;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { double f0; } gm_tidu2er0d7h95;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint16_t f0; } gm_tu0pangbbaeec;
_Static_assert(sizeof(gm_cs32e03j420uj1) == 24 && _Alignof(gm_cs32e03j420uj1) == 8 && offsetof(gm_cs32e03j420uj1, f0) == 0 && offsetof(gm_cs32e03j420uj1, f1) == 8 && offsetof(gm_cs32e03j420uj1, f2) == 16 && offsetof(gm_cs32e03j420uj1, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t6kvj62qe5fp2) == 40 && _Alignof(gm_t6kvj62qe5fp2) == 1 && offsetof(gm_t6kvj62qe5fp2, a) == 0, "layout of `[40]u8`");
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tidu2er0d7h95) == 8 && _Alignof(gm_tidu2er0d7h95) == 8 && offsetof(gm_tidu2er0d7h95, f0) == 0, "layout of `(f64,)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_t88rcucg1b7uk a[2]; } gm_tqsk8dt6ib3qq;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_tu0pangbbaeec) == 2 && _Alignof(gm_tu0pangbbaeec) == 2 && offsetof(gm_tu0pangbbaeec, f0) == 0, "layout of `(u16,)`");
typedef struct { gm_b16_8 f0; uint16_t f1; uint8_t pe[6]; } gm_tvaas22dl64e0;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { uint64_t f0; gm_tiilmfd16v3fc f1; } gm_t4f5fr60fo50r;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(i: usize, x: Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tqsk8dt6ib3qq) == 8 && _Alignof(gm_tqsk8dt6ib3qq) == 4 && offsetof(gm_tqsk8dt6ib3qq, a) == 0, "layout of `[2]Ty`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_tvaas22dl64e0) == 24 && _Alignof(gm_tvaas22dl64e0) == 8 && offsetof(gm_tvaas22dl64e0, f0) == 0 && offsetof(gm_tvaas22dl64e0, f1) == 16, "layout of `(string, u16)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4f5fr60fo50r) == 32 && _Alignof(gm_t4f5fr60fo50r) == 8 && offsetof(gm_t4f5fr60fo50r, f0) == 0 && offsetof(gm_t4f5fr60fo50r, f1) == 8, "layout of `(i: usize, x: EffectRef)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; uint32_t v17; gm_tnpifv20irnph v18; uint32_t v19; } f1; } gm_t53at80pfdus3;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; gm_t428ue2u3hf5g v1; } f1; } gm_toa2vhe3l4hfr;
_Static_assert(sizeof(gm_t53at80pfdus3) == 56 && _Alignof(gm_t53at80pfdus3) == 8 && offsetof(gm_t53at80pfdus3, f0) == 0 && offsetof(gm_t53at80pfdus3, f1) == 8, "layout of `TyKind`");
typedef struct { uint64_t f0; gm_toa2vhe3l4hfr f1; } gm_tdr8bh2bm3fc8;
_Static_assert(sizeof(gm_toa2vhe3l4hfr) == 40 && _Alignof(gm_toa2vhe3l4hfr) == 8 && offsetof(gm_toa2vhe3l4hfr, f0) == 0 && offsetof(gm_toa2vhe3l4hfr, f1) == 8, "layout of `GenericArg`");
_Static_assert(sizeof(gm_tdr8bh2bm3fc8) == 48 && _Alignof(gm_tdr8bh2bm3fc8) == 8 && offsetof(gm_tdr8bh2bm3fc8, f0) == 0 && offsetof(gm_tdr8bh2bm3fc8, f1) == 8, "layout of `(i: usize, x: GenericArg)`");
struct gm_fr_adt_name_h7mjik7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_args_881ap90 {
    gm_frame h;
    gm_toa2vhe3l4hfr l6; /* a */
    gm_b0_1 ret;
};
struct gm_fr_components_dvsj2j9 {
    gm_frame h;
    gm_tddtjfggdat0d l25; /* sig */
    gm_tddtjfggdat0d l26; /* sig */
    gm_b0_1 ret;
};
struct gm_fr_effect_name_prpp0ip {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_effect_ref_6sjtehp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_effects_mg3vf2a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_gu67n99 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_is_empty_set_3vntabf {
    gm_frame h;
    gm_toa2vhe3l4hfr l1; /* a */
    uint8_t ret;
};
struct gm_fr_is_unit_n83ttnb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_fr74f0n {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_t53at80pfdus3 ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_param_name_rbnop5l {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_parse_exponent_4uekfcv {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_show_effects_vieja9u {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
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
struct gm_fr_sig_uguln8a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_template_9o92cvv {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_ty_vka2r8h {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_0f0dp07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_2q6gmep {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_8gmb252 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_debug_string_pns0400 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_e9824eu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_float_7p0icl6 {
    gm_frame h;
    gm_trqfvmjtt4sij l7; /* digits */
    gm_b0_1 ret;
};
struct gm_fr_write_g9nufph {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_int_lq1ktof {
    gm_frame h;
    gm_t6kvj62qe5fp2 l8; /* digits */
    gm_b0_1 ret;
};
struct gm_fr_write_kki8q0t {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_m28h1lv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_n5e95le {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_u50pgu2 {
    gm_frame h;
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b);
inline bool gm_eqo3v9599nus(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_adt_name_h7mjik7(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_args_881ap90(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_components_dvsj2j9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_effect_name_prpp0ip(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_effect_ref_6sjtehp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_effects_mg3vf2a(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6dvr333(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gu67n99(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_hdeg351(gm_b16_8 a0, uint8_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_empty_set_3vntabf(void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_empty_set_3vntabf_c(void * a0, gm_toa2vhe3l4hfr a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_n83ttnb(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_key_fr74f0n(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_len_op_symbol_2qoiciu(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_param_name_rbnop5l(void * a0, uint32_t a1);
__attribute__((aligned(4))) int64_t gm_f_parse_exponent_4uekfcv(gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) gm_cs32e03j420uj1 gm_f_printer_h7jigd7_c(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_effects_vieja9u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_sig_uguln8a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint32_t gm_f_template_9o92cvv(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_0f0dp07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tu0pangbbaeec a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_2jdd77g(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_2q6gmep(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_8gmb252(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_debug_string_pns0400(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_e9824eu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_float_7p0icl6(void *env, gm_node *cx, gm_node *inst, double a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_g9nufph(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_hqo1u7h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_int_lq1ktof(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_kfkm5rj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tu0pangbbaeec a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kki8q0t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_m28h1lv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_n5e95le(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_u50pgu2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_uqn5uk3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_b16_8 a3);
extern const uint8_t gm_s0i3i86nphpsh[6];
extern const uint8_t gm_s0iqiubfm7e7e[7];
extern const uint8_t gm_s0k04b3r99uqd[10];
extern const uint8_t gm_s0lrfrtvffhu7[4];
extern const uint8_t gm_s0m0qaokk51g0[4];
extern const uint8_t gm_s0m9d22aen6f8[2];
extern const uint8_t gm_s15tjb1oda5hu[6];
extern const uint8_t gm_s1rqgg2ibsis6[10];
extern const uint8_t gm_s22g482qk7a40[3];
extern const uint8_t gm_s2737i1iq57nf[5];
extern const uint8_t gm_s2v5amvfkfoll[3];
extern const uint8_t gm_s3cv29r83pgn4[6];
extern const uint8_t gm_s3ndsddjcvskd[3];
extern const uint8_t gm_s3p8gug7bvl1p[3];
extern const uint8_t gm_s4imhc4v1tf2p[10];
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s579fb7l5l6df[3];
extern const uint8_t gm_s5j8t1cg2erp9[8];
extern const uint8_t gm_s6groq37ram3h[6];
extern const uint8_t gm_s6gt8b7hsisgu[3];
extern const uint8_t gm_s7mhpbh399e5s[4];
extern const uint8_t gm_s929lennfd3g6[5];
extern const uint8_t gm_s9cb6j5ok7bdk[3];
extern const uint8_t gm_sb7t8ia5pj1l5[19];
extern const uint8_t gm_sbvutvpa8pe3d[3];
extern const uint8_t gm_scp1b2sk2nlmr[8];
extern const uint8_t gm_sd66vi8qjocp9[5];
extern const uint8_t gm_sdbvaa960ee0f[5];
extern const uint8_t gm_sddmbtkcc2n83[11];
extern const uint8_t gm_segch6a5dme9u[5];
extern const uint8_t gm_sehko5bb96s6p[5];
extern const uint8_t gm_sfif278eeflhm[4];
extern const uint8_t gm_sfqmvjqk1sdmt[6];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_shsv7bl83q04d[9];
extern const uint8_t gm_si7vj1dcaqhfd[5];
extern const uint8_t gm_sic5vsema0r36[8];
extern const uint8_t gm_sitlbs33jqqal[2];
extern const uint8_t gm_sj21lfdl9q0t4[6];
extern const uint8_t gm_sjq55q61p743j[3];
extern const uint8_t gm_sl5h9isb3bijl[5];
extern const uint8_t gm_slolcr6ikvg33[7];
extern const uint8_t gm_sm337p11h7spc[8];
extern const uint8_t gm_smee1janbl2t9[3];
extern const uint8_t gm_snja7imrvdfb7[11];
extern const uint8_t gm_sns75reqq32d2[4];
extern const uint8_t gm_so31m6feg820p[4];
extern const uint8_t gm_sogehh8t1m7tn[6];
extern const uint8_t gm_soqt3jnmovq5l[4];
extern const uint8_t gm_sqm2dbl8kpvcq[4];
extern const uint8_t gm_squedv51820an[5];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src2ah81i3aa8hm[];
extern const char gm_srcp2qdr7uqsmui[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_srs1vrn2uaams[2];
extern const uint8_t gm_sut5kfu0n4de9[5];
extern const gm_tmpl gm_tpl9d1siq0c9pir;
extern const gm_tmpl gm_tplblsk2k5t46dn;
extern const gm_tmpl gm_tpld1ficc6ikf1e;
extern const gm_tmpl gm_tpldofkl5m8hqug;
extern const gm_tmpl gm_tplei8v65ors6jc;
extern const gm_tmpl gm_tplf3c2iulsht2e;
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const gm_tmpl gm_tplngsd5kcuu6fv;
extern const gm_tmpl gm_tplolonhuuitsj2;
extern const gm_tmpl gm_tpls4d220l28nlk;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b) {
    return (a[0] != 0) == (b[0] != 0);
}
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint16_t, a) == GM_LD(uint16_t, b);
}
inline bool gm_eqo3v9599nus(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq929lennfd3(a + 0, b + 0)) return false;
    if (!gm_eq9oqmmiu8qc(a + 2, b + 2)) return false;
    return true;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_adt_name_h7mjik7(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_adt_name_h7mjik7 F;
    void * gm_l0; /* t */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 136));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 136) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 268, 59);
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t3) + (uintptr_t)t5 * 16));
    F.ret = t6;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gu67n99(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0) {
    struct gm_fr_format_gu67n99 F;
    gm_tidu2er0d7h95 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tidu2er0d7h95 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_6dvr333((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_effects_vieja9u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_show_effects_vieja9u F;
    void * gm_l0; /* t */
    void * gm_l1; /* set */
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
    gm_b0_1 t8 = gm_f_effects_mg3vf2a((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) uint32_t gm_f_template_9o92cvv(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_template_9o92cvv F;
    void * gm_l0; /* t */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 176));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 176) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 276, 56);
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t3) + (uintptr_t)t5 * 4));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_0f0dp07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tu0pangbbaeec a1) {
    struct gm_fr_write_0f0dp07 F;
    void * gm_l0; /* l */
    gm_tu0pangbbaeec gm_l1; /* args */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tu0pangbbaeec t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_so31m6feg820p));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_kfkm5rj((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpldofkl5m8hqug), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_2q6gmep(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_2q6gmep F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s0k04b3r99uqd));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(9));
    gm_b0_1 t5 = gm_f_write_hqo1u7h((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplblsk2k5t46dn), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_8gmb252(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_8gmb252 F;
    void * gm_l0; /* l */
    gm_tvaas22dl64e0 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sl5h9isb3bijl));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b0_1 t4 = gm_f_write_2jdd77g((void *)NULL, cx, NULL, t2, &(*(gm_tvaas22dl64e0 *)((uint8_t *)a1)), ((void *)&gm_tplei8v65ors6jc), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_e9824eu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_e9824eu F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sqm2dbl8kpvcq));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplf3c2iulsht2e), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_g9nufph(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_g9nufph F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sd66vi8qjocp9));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplngsd5kcuu6fv), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kki8q0t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_write_kki8q0t F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_snja7imrvdfb7));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(10));
    gm_b0_1 t5 = gm_f_write_uqn5uk3((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl9d1siq0c9pir), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_m28h1lv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_m28h1lv F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sut5kfu0n4de9));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpld1ficc6ikf1e), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_n5e95le(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_n5e95le F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sddmbtkcc2n83));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(10));
    gm_b0_1 t5 = gm_f_write_hqo1u7h((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplolonhuuitsj2), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_u50pgu2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_u50pgu2 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_si7vj1dcaqhfd));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_hqo1u7h((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpls4d220l28nlk), t4);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_args_881ap90(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_args_881ap90 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* args */
    uint64_t gm_l2; /* n */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    gm_t88rcucg1b7uk gm_l7; /* t */
    gm_t428ue2u3hf5g gm_l8; /* k */
    GM_STACK_CHECK(&F, 517u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tdr8bh2bm3fc8 gm_l9;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l2 = t13;
    {
        for (;;) {
            uint64_t t14 = gm_l2;
            uint8_t t15 = (t14 > ((uint64_t)0ULL));
            if (!t15) {
                goto gm_lb1;
            }
            void * t16 = gm_l0;
            void * t17 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint64_t t19 = gm_l2;
            uint64_t r20; bool o21 = __builtin_sub_overflow(t19, ((uint64_t)1ULL), &r20);
            if (o21) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 203, 41);
            uint64_t t22 = r20;
            if ((uintptr_t)t22 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t22, t18, gm_srcp2qdr7uqsmui, 203, 36);
            uint8_t t23 = gm_f_is_empty_set_3vntabf(t16, &(*(gm_toa2vhe3l4hfr *)(((uint8_t *)t17) + (uintptr_t)t22 * 40)));
            if (!t23) {
                goto gm_lb1;
            }
            {
                uint64_t t24 = gm_l2;
                uint64_t r25; bool o26 = __builtin_sub_overflow(t24, ((uint64_t)1ULL), &r25);
                if (o26) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 203, 51);
                uint64_t t27 = r25;
                gm_l2 = t27;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t28 = gm_l2;
    uint8_t t29 = ((t28 == ((uint64_t)0ULL)));
    if (t29) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t30 = gm_l0;
    void * t31 = GM_LD(void *, (((uint8_t *)t30) + 8));
    gm_b0_1 t32 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t31, ((uint8_t)40ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t33 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t35 = gm_l2;
    uint64_t t36 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t37 = (uintptr_t)t35;
    if (t36 > t37 || t37 > (uintptr_t)t34) gm_trap_slice(t36, t37, t34, gm_srcp2qdr7uqsmui, 206, 27);
    uint64_t t38 = ((uintptr_t)t35) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t39;
    GM_ST(void *, (uint8_t *)&t39, (void *)(((uint8_t *)t33 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(t38));
    gm_l3 = t39;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t40 = gm_l4;
            uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t42 = (t40 < t41);
            if (!t42) {
                goto gm_lb4;
            }
            {
                {
                    uint64_t t43 = gm_l4;
                    void * t44 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t46 = gm_l4;
                    gm_toa2vhe3l4hfr t47 = GM_LD(gm_toa2vhe3l4hfr, (((uint8_t *)t44) + (uintptr_t)t46 * 40));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l9 + 0), t43);
                    GM_ST(gm_toa2vhe3l4hfr, ((uint8_t *)&gm_l9 + 8), t47);
                }
                {
                    {
                        uint64_t t48 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                        gm_l5 = t48;
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l9) + 8), 40);
                        uint64_t t49 = gm_l5;
                        uint8_t t50 = (t49 > ((uint64_t)0ULL));
                        if (t50) {
                            void * t51 = gm_l0;
                            void * t52 = GM_LD(void *, (((uint8_t *)t51) + 8));
                            gm_b16_8 t53;
                            GM_ST(void *, (uint8_t *)&t53, (void *)(gm_sg5gdnrith2i6));
                            GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(2));
                            gm_b0_1 t54 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t52, t53);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            {
                                uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                uint8_t t56 = (uint8_t)(t55 == ((uint8_t)0ULL));
                                if (!t56) {
                                    goto gm_lb10;
                                }
                                gm_t88rcucg1b7uk t57 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l6) + 8));
                                gm_l7 = t57;
                                void * t58 = gm_l0;
                                gm_t88rcucg1b7uk t59 = gm_l7;
                                gm_b0_1 t60 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t58, t59);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb9;
                            }
gm_lb10:;
                            {
                                uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                uint8_t t62 = (uint8_t)(t61 == ((uint8_t)1ULL));
                                if (!t62) {
                                    goto gm_lb11;
                                }
                                memmove(((uint8_t *)&gm_l8), (((uint8_t *)&F.l6) + 8), 32);
                                void * t63 = gm_l0;
                                void * t64 = (void *)((uint8_t *)&gm_l8);
                                gm_b0_1 t65 = gm_f_key_fr74f0n((void *)NULL, cx, NULL, t63, t64);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb9;
                            }
gm_lb11:;
                            gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 208, 9);
                        }
gm_lb9:;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 206, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t66 = gm_l4;
            uint64_t r67; bool o68 = __builtin_add_overflow(t66, ((uint64_t)1ULL), &r67);
            uint64_t t69 = r67;
            gm_l4 = t69;
        }
    }
gm_lb4:;
    void * t70 = gm_l0;
    void * t71 = GM_LD(void *, (((uint8_t *)t70) + 8));
    gm_b0_1 t72 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t71, ((uint8_t)41ULL));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_components_dvsj2j9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_components_dvsj2j9 F;
    void * gm_l0; /* p */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    void * gm_l2; /* out */
    uint8_t gm_l3; /* signed */
    uint16_t gm_l4; /* bits */
    uint16_t gm_l5; /* bits */
    uint8_t gm_l6; /* c */
    gm_t88rcucg1b7uk gm_l7; /* t */
    uint8_t gm_l8; /* c */
    gm_t88rcucg1b7uk gm_l9; /* t */
    uint8_t gm_l10; /* c */
    gm_t88rcucg1b7uk gm_l11; /* t */
    uint64_t gm_l12; /* len */
    gm_t88rcucg1b7uk gm_l13; /* elem */
    gm_tnnjeerolos0a gm_l14; /* kind */
    gm_t88rcucg1b7uk gm_l15; /* e */
    gm_b16_8 gm_l16; /* elems */
    gm_b16_8 gm_l17; /* names */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* i */
    gm_t88rcucg1b7uk gm_l21; /* t */
    gm_t88rcucg1b7uk gm_l22; /* t */
    gm_t88rcucg1b7uk gm_l23; /* err */
    gm_t88rcucg1b7uk gm_l24; /* ok */
    uint32_t gm_l27; /* id */
    gm_b16_8 gm_l28; /* args */
    gm_b16_8 gm_l29; /* name */
    gm_t88rcucg1b7uk gm_l30; /* t */
    gm_t88rcucg1b7uk gm_l31; /* t */
    uint32_t gm_l32; /* id */
    gm_t88rcucg1b7uk gm_l33; /* len */
    gm_t88rcucg1b7uk gm_l34; /* elem */
    gm_t9qkh0rsooc8d gm_l35; /* op */
    gm_t88rcucg1b7uk gm_l36; /* lhs */
    gm_t88rcucg1b7uk gm_l37; /* rhs */
    gm_tqsk8dt6ib3qq gm_l38; /* <temporary array> */
    gm_b16_8 gm_l39; /* <tmp> */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* i */
    gm_t88rcucg1b7uk gm_l42; /* t */
    gm_t428ue2u3hf5g gm_l43; /* k */
    gm_tnpifv20irnph gm_l44; /* set */
    GM_STACK_CHECK(&F, 2495u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t53at80pfdus3 gm_l45;
    gm_b16_8 gm_l46;
    gm_b16_8 gm_l47;
    gm_b16_8 gm_l48;
    gm_b16_8 gm_l49;
    gm_tlcm4lvu3g1a8 gm_l50;
    gm_tlcm4lvu3g1a8 gm_l51;
    uint8_t gm_l52;
    gm_t53at80pfdus3 gm_l53;
    {
        void * t56 = gm_l0;
        void * t57 = GM_LD(void *, (((uint8_t *)t56) + 8));
        gm_l2 = t57;
        void * t58 = gm_l0;
        void * t59 = GM_LD(void *, ((uint8_t *)t58));
        gm_t88rcucg1b7uk t60 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l45, t59, GM_CONV(gm_csguankko4lmhd, t60));
        {
            {
                {
                    uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t62 = (uint8_t)(t61 == ((uint8_t)0ULL));
                    if (!t62) {
                        goto gm_lb2;
                    }
                    uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 8));
                    gm_l3 = t63;
                    uint16_t t64 = GM_LD(uint16_t, ((((uint8_t *)&gm_l45) + 8) + 2));
                    gm_l4 = t64;
                    void * t65 = gm_l2;
                    uint8_t t66 = gm_l3;
                    if (t66) {
                        gm_b16_8 t67;
                        GM_ST(void *, (uint8_t *)&t67, (void *)(gm_sitlbs33jqqal));
                        GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(1));
                        gm_l46 = t67;
                    } else {
                        gm_b16_8 t68;
                        GM_ST(void *, (uint8_t *)&t68, (void *)(gm_s0m9d22aen6f8));
                        GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(1));
                        gm_l46 = t68;
                    }
                    gm_b16_8 t69 = gm_l46;
                    uint16_t t70 = gm_l4;
                    gm_tvaas22dl64e0 t71;
                    GM_ST(uint16_t, (uint8_t *)&t71 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&t71 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&t71 + 0), t69);
                    GM_ST(uint16_t, ((uint8_t *)&t71 + 16), t70);
                    gm_b0_1 t72 = gm_f_write_8gmb252((void *)NULL, cx, NULL, t65, &t71);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t74 = (uint8_t)(t73 == ((uint8_t)1ULL));
                    if (!t74) {
                        goto gm_lb3;
                    }
                    void * t75 = gm_l2;
                    gm_b16_8 t76;
                    GM_ST(void *, (uint8_t *)&t76, (void *)(gm_s6groq37ram3h));
                    GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(5));
                    gm_b0_1 t77 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t75, t76);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb3:;
                {
                    uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t79 = (uint8_t)(t78 == ((uint8_t)2ULL));
                    if (!t79) {
                        goto gm_lb4;
                    }
                    void * t80 = gm_l2;
                    gm_b16_8 t81;
                    GM_ST(void *, (uint8_t *)&t81, (void *)(gm_s0i3i86nphpsh));
                    GM_ST(uintptr_t, (uint8_t *)&t81 + 8, (uintptr_t)(5));
                    gm_b0_1 t82 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t80, t81);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb4:;
                {
                    uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t84 = (uint8_t)(t83 == ((uint8_t)3ULL));
                    if (!t84) {
                        goto gm_lb5;
                    }
                    uint16_t t85 = GM_LD(uint16_t, (((uint8_t *)&gm_l45) + 8));
                    gm_l5 = t85;
                    void * t86 = gm_l2;
                    uint16_t t87 = gm_l5;
                    gm_tu0pangbbaeec t88;
                    GM_ST(uint16_t, ((uint8_t *)&t88 + 0), t87);
                    gm_b0_1 t89 = gm_f_write_0f0dp07((void *)NULL, cx, NULL, t86, t88);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb5:;
                {
                    uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t91 = (uint8_t)(t90 == ((uint8_t)4ULL));
                    if (!t91) {
                        goto gm_lb6;
                    }
                    void * t92 = gm_l2;
                    gm_b16_8 t93;
                    GM_ST(void *, (uint8_t *)&t93, (void *)(gm_s929lennfd3g6));
                    GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(4));
                    gm_b0_1 t94 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t92, t93);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb6:;
                {
                    uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t96 = (uint8_t)(t95 == ((uint8_t)5ULL));
                    if (!t96) {
                        goto gm_lb7;
                    }
                    void * t97 = gm_l2;
                    gm_b16_8 t98;
                    GM_ST(void *, (uint8_t *)&t98, (void *)(gm_s3cv29r83pgn4));
                    GM_ST(uintptr_t, (uint8_t *)&t98 + 8, (uintptr_t)(5));
                    gm_b0_1 t99 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t97, t98);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb7:;
                {
                    uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t101 = (uint8_t)(t100 == ((uint8_t)6ULL));
                    if (!t101) {
                        goto gm_lb8;
                    }
                    void * t102 = gm_l2;
                    gm_b16_8 t103;
                    GM_ST(void *, (uint8_t *)&t103, (void *)(gm_s2737i1iq57nf));
                    GM_ST(uintptr_t, (uint8_t *)&t103 + 8, (uintptr_t)(4));
                    gm_b0_1 t104 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t102, t103);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t106 = (uint8_t)(t105 == ((uint8_t)7ULL));
                    if (!t106) {
                        goto gm_lb9;
                    }
                    void * t107 = gm_l2;
                    gm_b16_8 t108;
                    GM_ST(void *, (uint8_t *)&t108, (void *)(gm_slolcr6ikvg33));
                    GM_ST(uintptr_t, (uint8_t *)&t108 + 8, (uintptr_t)(6));
                    gm_b0_1 t109 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t107, t108);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb9:;
                {
                    uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t111 = (uint8_t)(t110 == ((uint8_t)8ULL));
                    if (!t111) {
                        goto gm_lb10;
                    }
                    uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 8));
                    gm_l6 = t112;
                    gm_t88rcucg1b7uk t113 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l45) + 8) + 4));
                    gm_l7 = t113;
                    void * t114 = gm_l2;
                    uint8_t t115 = gm_l6;
                    if (t115) {
                        gm_b16_8 t116;
                        GM_ST(void *, (uint8_t *)&t116, (void *)(gm_sm337p11h7spc));
                        GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(7));
                        gm_l47 = t116;
                    } else {
                        gm_b16_8 t117;
                        GM_ST(void *, (uint8_t *)&t117, (void *)(gm_srs1vrn2uaams));
                        GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(1));
                        gm_l47 = t117;
                    }
                    gm_b16_8 t118 = gm_l47;
                    gm_b0_1 t119 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t114, t118);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t120 = gm_l0;
                    gm_t88rcucg1b7uk t121 = gm_l7;
                    gm_b0_1 t122 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t120, t121);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb10:;
                {
                    uint8_t t123 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t124 = (uint8_t)(t123 == ((uint8_t)9ULL));
                    if (!t124) {
                        goto gm_lb11;
                    }
                    uint8_t t125 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 8));
                    gm_l8 = t125;
                    gm_t88rcucg1b7uk t126 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l45) + 8) + 4));
                    gm_l9 = t126;
                    void * t127 = gm_l2;
                    uint8_t t128 = gm_l8;
                    if (t128) {
                        gm_b16_8 t129;
                        GM_ST(void *, (uint8_t *)&t129, (void *)(gm_s1rqgg2ibsis6));
                        GM_ST(uintptr_t, (uint8_t *)&t129 + 8, (uintptr_t)(9));
                        gm_l48 = t129;
                    } else {
                        gm_b16_8 t130;
                        GM_ST(void *, (uint8_t *)&t130, (void *)(gm_sfif278eeflhm));
                        GM_ST(uintptr_t, (uint8_t *)&t130 + 8, (uintptr_t)(3));
                        gm_l48 = t130;
                    }
                    gm_b16_8 t131 = gm_l48;
                    gm_b0_1 t132 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t127, t131);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t133 = gm_l0;
                    gm_t88rcucg1b7uk t134 = gm_l9;
                    gm_b0_1 t135 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t133, t134);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t136 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t137 = (uint8_t)(t136 == ((uint8_t)10ULL));
                    if (!t137) {
                        goto gm_lb12;
                    }
                    uint8_t t138 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 8));
                    gm_l10 = t138;
                    gm_t88rcucg1b7uk t139 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l45) + 8) + 4));
                    gm_l11 = t139;
                    {
                        {
                            uint8_t t140 = gm_l10;
                            if (!t140) {
                                goto gm_lb14;
                            }
                            {
                                void * t141 = gm_l0;
                                void * t142 = GM_LD(void *, ((uint8_t *)t141));
                                gm_t88rcucg1b7uk t143 = gm_l11;
                                gm_t53at80pfdus3 t144;
                                gm_f_kind_jcnt4hm((void *)&t144, t142, GM_CONV(gm_csguankko4lmhd, t143));
                                gm_tjcj4j2gbh6c8 t145;
                                GM_ST(uint8_t, (uint8_t *)&t145 + 1, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t145 + 0), ((uint8_t)0));
                                GM_ST(uint16_t, ((uint8_t *)&t145 + 2), ((uint16_t)8ULL));
                                uint8_t t146 = GM_LD(uint8_t, (((uint8_t *)&t144) + 0));
                                uint8_t t147 = (uint8_t)(t146 == ((uint8_t)0ULL));
                                if (t147) {
                                    gm_tjcj4j2gbh6c8 t148 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t144) + 8));
                                    t147 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t148), ((uint8_t *)&t145));
                                }
                                uint8_t t149 = (uint8_t)(t147);
                                if (!t149) {
                                    goto gm_lb14;
                                }
                            }
                            void * t150 = gm_l2;
                            gm_b16_8 t151;
                            GM_ST(void *, (uint8_t *)&t151, (void *)(gm_s0iqiubfm7e7e));
                            GM_ST(uintptr_t, (uint8_t *)&t151 + 8, (uintptr_t)(6));
                            gm_b0_1 t152 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t150, t151);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb13;
                        }
gm_lb14:;
                        void * t153 = gm_l2;
                        uint8_t t154 = gm_l10;
                        if (t154) {
                            gm_b16_8 t155;
                            GM_ST(void *, (uint8_t *)&t155, (void *)(gm_shsv7bl83q04d));
                            GM_ST(uintptr_t, (uint8_t *)&t155 + 8, (uintptr_t)(8));
                            gm_l49 = t155;
                        } else {
                            gm_b16_8 t156;
                            GM_ST(void *, (uint8_t *)&t156, (void *)(gm_s3ndsddjcvskd));
                            GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(2));
                            gm_l49 = t156;
                        }
                        gm_b16_8 t157 = gm_l49;
                        gm_b0_1 t158 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t153, t157);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t159 = gm_l0;
                        gm_t88rcucg1b7uk t160 = gm_l11;
                        gm_b0_1 t161 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t159, t160);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
gm_lb13:;
                    goto gm_lb1;
                }
gm_lb12:;
            }
            {
                {
                    uint8_t t162 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t163 = (uint8_t)(t162 == ((uint8_t)11ULL));
                    if (!t163) {
                        goto gm_lb15;
                    }
                    uint64_t t164 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                    gm_l12 = t164;
                    gm_t88rcucg1b7uk t165 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l45) + 8) + 8));
                    gm_l13 = t165;
                    gm_tnnjeerolos0a t166 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&gm_l45) + 8) + 12));
                    gm_l14 = t166;
                    {
                        {
                            uint8_t t167 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                            uint8_t t168 = (uint8_t)(t167 == ((uint8_t)1ULL));
                            if (!t168) {
                                goto gm_lb17;
                            }
                            gm_t88rcucg1b7uk t169 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l14) + 4));
                            gm_l15 = t169;
                            void * t170 = gm_l2;
                            gm_b0_1 t171 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t170, ((uint8_t)91ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t172 = gm_l0;
                            gm_t88rcucg1b7uk t173 = gm_l15;
                            gm_b0_1 t174 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t172, t173);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t175 = gm_l2;
                            gm_b0_1 t176 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t175, ((uint8_t)93ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        {
                            uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                            uint8_t t178 = (uint8_t)(t177 == ((uint8_t)2ULL));
                            if (!t178) {
                                goto gm_lb18;
                            }
                            void * t179 = gm_l2;
                            uint64_t t180 = gm_l12;
                            gm_t4ce0jd3tdro4 t181;
                            GM_ST(uint64_t, ((uint8_t *)&t181 + 0), t180);
                            gm_b0_1 t182 = gm_f_write_n5e95le((void *)NULL, cx, NULL, t179, t181);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb16;
                        }
gm_lb18:;
                        {
                            uint8_t t183 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                            uint8_t t184 = (uint8_t)(t183 == ((uint8_t)3ULL));
                            if (!t184) {
                                goto gm_lb19;
                            }
                            void * t185 = gm_l2;
                            uint64_t t186 = gm_l12;
                            gm_t4ce0jd3tdro4 t187;
                            GM_ST(uint64_t, ((uint8_t *)&t187 + 0), t186);
                            gm_b0_1 t188 = gm_f_write_2q6gmep((void *)NULL, cx, NULL, t185, t187);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb16;
                        }
gm_lb19:;
                        {
                            uint8_t t189 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                            uint8_t t190 = (uint8_t)(t189 == ((uint8_t)0ULL));
                            if (!t190) {
                                goto gm_lb20;
                            }
                            void * t191 = gm_l2;
                            uint64_t t192 = gm_l12;
                            gm_t4ce0jd3tdro4 t193;
                            GM_ST(uint64_t, ((uint8_t *)&t193 + 0), t192);
                            gm_b0_1 t194 = gm_f_write_u50pgu2((void *)NULL, cx, NULL, t191, t193);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb16;
                        }
gm_lb20:;
                        gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 81, 13);
                    }
gm_lb16:;
                    void * t195 = gm_l0;
                    gm_t88rcucg1b7uk t196 = gm_l13;
                    gm_b0_1 t197 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t195, t196);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb15:;
                {
                    uint8_t t198 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t199 = (uint8_t)(t198 == ((uint8_t)12ULL));
                    if (!t199) {
                        goto gm_lb21;
                    }
                    gm_b16_8 t200 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l45) + 8));
                    gm_l16 = t200;
                    gm_b16_8 t201 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l45) + 8) + 16));
                    gm_l17 = t201;
                    void * t202 = gm_l2;
                    gm_b0_1 t203 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t202, ((uint8_t)40ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t204 = gm_l16;
                    gm_l18 = t204;
                    gm_l19 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t205 = gm_l19;
                            uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                            uint8_t t207 = (t205 < t206);
                            if (!t207) {
                                goto gm_lb22;
                            }
                            {
                                uint64_t t208 = gm_l19;
                                void * t209 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                uint64_t t210 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                uint64_t t211 = gm_l19;
                                gm_t88rcucg1b7uk t212 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t209) + (uintptr_t)t211 * 4));
                                gm_tlcm4lvu3g1a8 t213;
                                GM_ST(uint32_t, (uint8_t *)&t213 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t213 + 0), t208);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t213 + 8), t212);
                                gm_l50 = t213;
                                {
                                    {
                                        uint64_t t214 = GM_LD(uint64_t, ((uint8_t *)&gm_l50));
                                        gm_l20 = t214;
                                        gm_t88rcucg1b7uk t215 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l50) + 8));
                                        gm_l21 = t215;
                                        uint64_t t216 = gm_l20;
                                        uint8_t t217 = (t216 > ((uint64_t)0ULL));
                                        if (t217) {
                                            void * t218 = gm_l2;
                                            gm_b16_8 t219;
                                            GM_ST(void *, (uint8_t *)&t219, (void *)(gm_sg5gdnrith2i6));
                                            GM_ST(uintptr_t, (uint8_t *)&t219 + 8, (uintptr_t)(2));
                                            gm_b0_1 t220 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t218, t219);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                        uint8_t t222 = (t221 > ((uint64_t)0ULL));
                                        if (t222) {
                                            void * t223 = gm_l2;
                                            void * t224 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                            uint64_t t225 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                            uint64_t t226 = gm_l20;
                                            if ((uintptr_t)t226 >= (uintptr_t)(t225)) gm_trap_index((uintptr_t)t226, t225, gm_srcp2qdr7uqsmui, 97, 54);
                                            gm_b16_8 t227 = GM_LD(gm_b16_8, (((uint8_t *)t224) + (uintptr_t)t226 * 16));
                                            gm_tnpifv20irnph t228;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t228 + 0), t227);
                                            gm_b0_1 t229 = gm_f_write_g9nufph((void *)NULL, cx, NULL, t223, t228);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        void * t230 = gm_l0;
                                        gm_t88rcucg1b7uk t231 = gm_l21;
                                        gm_b0_1 t232 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t230, t231);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb25;
                                    }
gm_lb26:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 95, 13);
                                }
gm_lb25:;
                            }
gm_lb24:;
                            uint64_t t233 = gm_l19;
                            uint64_t r234; bool o235 = __builtin_add_overflow(t233, ((uint64_t)1ULL), &r234);
                            uint64_t t236 = r234;
                            gm_l19 = t236;
                        }
                    }
gm_lb22:;
                    {
                        {
                            uint64_t t237 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint8_t t238 = ((t237 == ((uint64_t)1ULL)));
                            if (!t238) {
                                goto gm_lb28;
                            }
                            uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                            uint8_t t240 = ((t239 == ((uint64_t)0ULL)));
                            if (!t240) {
                                goto gm_lb28;
                            }
                            void * t241 = gm_l2;
                            gm_b0_1 t242 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t241, ((uint8_t)44ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb27;
                        }
gm_lb28:;
                    }
gm_lb27:;
                    void * t243 = gm_l2;
                    gm_b0_1 t244 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t243, ((uint8_t)41ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb21:;
            }
            {
                {
                    uint8_t t245 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t246 = (uint8_t)(t245 == ((uint8_t)13ULL));
                    if (!t246) {
                        goto gm_lb29;
                    }
                    gm_t88rcucg1b7uk t247 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l45) + 8));
                    gm_l22 = t247;
                    void * t248 = gm_l2;
                    gm_b0_1 t249 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t248, ((uint8_t)63ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t250 = gm_l0;
                    gm_t88rcucg1b7uk t251 = gm_l22;
                    gm_b0_1 t252 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t250, t251);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb29:;
                {
                    uint8_t t253 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t254 = (uint8_t)(t253 == ((uint8_t)14ULL));
                    if (!t254) {
                        goto gm_lb30;
                    }
                    gm_t88rcucg1b7uk t255 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l45) + 8));
                    gm_l23 = t255;
                    gm_t88rcucg1b7uk t256 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l45) + 8) + 4));
                    gm_l24 = t256;
                    void * t257 = gm_l0;
                    gm_t88rcucg1b7uk t258 = gm_l23;
                    gm_b0_1 t259 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t257, t258);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t260 = gm_l2;
                    gm_b0_1 t261 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t260, ((uint8_t)33ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t262 = gm_l0;
                    gm_t88rcucg1b7uk t263 = gm_l24;
                    gm_b0_1 t264 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t262, t263);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb30:;
                {
                    uint8_t t265 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t266 = (uint8_t)(t265 == ((uint8_t)15ULL));
                    if (!t266) {
                        goto gm_lb31;
                    }
                    memmove(((uint8_t *)&F.l25), (((uint8_t *)&gm_l45) + 8), 48);
                    void * t267 = gm_l0;
                    gm_b16_8 t268;
                    GM_ST(void *, (uint8_t *)&t268, (void *)(gm_s579fb7l5l6df));
                    GM_ST(uintptr_t, (uint8_t *)&t268 + 8, (uintptr_t)(2));
                    void * t269 = (void *)((uint8_t *)&F.l25);
                    gm_b0_1 t270 = gm_f_sig_uguln8a((void *)NULL, cx, NULL, t267, t268, t269);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb31:;
                {
                    uint8_t t271 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t272 = (uint8_t)(t271 == ((uint8_t)16ULL));
                    if (!t272) {
                        goto gm_lb32;
                    }
                    memmove(((uint8_t *)&F.l26), (((uint8_t *)&gm_l45) + 8), 48);
                    void * t273 = gm_l0;
                    gm_b16_8 t274;
                    GM_ST(void *, (uint8_t *)&t274, (void *)(gm_s7mhpbh399e5s));
                    GM_ST(uintptr_t, (uint8_t *)&t274 + 8, (uintptr_t)(3));
                    void * t275 = (void *)((uint8_t *)&F.l26);
                    gm_b0_1 t276 = gm_f_sig_uguln8a((void *)NULL, cx, NULL, t273, t274, t275);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb32:;
                {
                    uint8_t t277 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t278 = (uint8_t)(t277 == ((uint8_t)17ULL));
                    if (!t278) {
                        goto gm_lb33;
                    }
                    uint32_t t279 = GM_LD(uint32_t, (((uint8_t *)&gm_l45) + 8));
                    gm_l27 = t279;
                    gm_b16_8 t280 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l45) + 8) + 8));
                    gm_l28 = t280;
                    void * t281 = gm_l0;
                    void * t282 = GM_LD(void *, ((uint8_t *)t281));
                    uint32_t t283 = gm_l27;
                    gm_b16_8 t284 = gm_f_adt_name_h7mjik7(t282, t283);
                    gm_l29 = t284;
                    void * t285 = gm_l2;
                    gm_b16_8 t286 = gm_l29;
                    gm_b0_1 t287 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t285, t286);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        {
                            uint64_t t288 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                            uint8_t t289 = ((t288 == ((uint64_t)1ULL)));
                            if (!t289) {
                                goto gm_lb35;
                            }
                            gm_b16_8 t290 = gm_l29;
                            gm_b16_8 t291;
                            GM_ST(void *, (uint8_t *)&t291, (void *)(gm_sj21lfdl9q0t4));
                            GM_ST(uintptr_t, (uint8_t *)&t291 + 8, (uintptr_t)(5));
                            uint8_t t292 = gm_f_starts_with_6vvt01e(t290, t291);
                            if (!t292) {
                                goto gm_lb35;
                            }
                            {
                                {
                                    void * t293 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                    uint64_t t294 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t294)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t294, gm_srcp2qdr7uqsmui, 120, 32);
                                    uint8_t t295 = GM_LD(uint8_t, ((((uint8_t *)t293) + (uintptr_t)((uint64_t)0ULL) * 40) + 0));
                                    uint8_t t296 = (uint8_t)(t295 == ((uint8_t)0ULL));
                                    if (!t296) {
                                        goto gm_lb37;
                                    }
                                    gm_t88rcucg1b7uk t297 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t293) + (uintptr_t)((uint64_t)0ULL) * 40) + 8));
                                    gm_l30 = t297;
                                    void * t298 = gm_l0;
                                    void * t299 = GM_LD(void *, ((uint8_t *)t298));
                                    uint32_t t300 = gm_l27;
                                    uint32_t t301 = gm_f_template_9o92cvv(t299, t300);
                                    uint32_t t302 = gm_l27;
                                    uint8_t t303 = ((t301 == t302));
                                    if (!t303) {
                                        goto gm_lb37;
                                    }
                                    void * t304 = gm_l0;
                                    gm_t88rcucg1b7uk t305 = gm_l30;
                                    gm_b0_1 t306 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t304, t305);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb36;
                                }
gm_lb37:;
                            }
gm_lb36:;
                            F.ret = GM_ZERO(gm_b0_1);
                            goto gm_fret;
                        }
gm_lb35:;
                    }
gm_lb34:;
                    void * t307 = gm_l0;
                    gm_b16_8 t308 = gm_l28;
                    gm_b0_1 t309 = gm_f_args_881ap90((void *)NULL, cx, NULL, t307, t308);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb33:;
            }
            {
                {
                    uint8_t t310 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t311 = (uint8_t)(t310 == ((uint8_t)18ULL));
                    if (!t311) {
                        goto gm_lb38;
                    }
                    gm_t88rcucg1b7uk t312 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l45) + 8));
                    gm_l31 = t312;
                    void * t313 = gm_l2;
                    gm_b16_8 t314;
                    GM_ST(void *, (uint8_t *)&t314, (void *)(gm_sfqmvjqk1sdmt));
                    GM_ST(uintptr_t, (uint8_t *)&t314 + 8, (uintptr_t)(5));
                    gm_b0_1 t315 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t313, t314);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t316 = gm_l0;
                    gm_t88rcucg1b7uk t317 = gm_l31;
                    gm_b0_1 t318 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t316, t317);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t319 = gm_l2;
                    gm_b0_1 t320 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t319, ((uint8_t)41ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb38:;
                {
                    uint8_t t321 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t322 = (uint8_t)(t321 == ((uint8_t)19ULL));
                    if (!t322) {
                        goto gm_lb39;
                    }
                    uint32_t t323 = GM_LD(uint32_t, (((uint8_t *)&gm_l45) + 8));
                    gm_l32 = t323;
                    void * t324 = gm_l2;
                    void * t325 = gm_l0;
                    void * t326 = GM_LD(void *, ((uint8_t *)t325));
                    uint32_t t327 = gm_l32;
                    gm_b16_8 t328 = gm_f_param_name_rbnop5l(t326, t327);
                    gm_b0_1 t329 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t324, t328);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb39:;
                {
                    uint8_t t330 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t331 = (uint8_t)(t330 == ((uint8_t)20ULL));
                    if (!t331) {
                        goto gm_lb40;
                    }
                    gm_t88rcucg1b7uk t332 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l45) + 8));
                    gm_l33 = t332;
                    gm_t88rcucg1b7uk t333 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l45) + 8) + 4));
                    gm_l34 = t333;
                    void * t334 = gm_l2;
                    gm_b0_1 t335 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t334, ((uint8_t)91ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t336 = gm_l0;
                    gm_t88rcucg1b7uk t337 = gm_l33;
                    gm_b0_1 t338 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t336, t337);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t339 = gm_l2;
                    gm_b0_1 t340 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t339, ((uint8_t)93ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t341 = gm_l0;
                    gm_t88rcucg1b7uk t342 = gm_l34;
                    gm_b0_1 t343 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t341, t342);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb40:;
                {
                    uint8_t t344 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t345 = (uint8_t)(t344 == ((uint8_t)22ULL));
                    if (!t345) {
                        goto gm_lb41;
                    }
                    gm_t9qkh0rsooc8d t346 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l45) + 8));
                    gm_l35 = t346;
                    gm_t88rcucg1b7uk t347 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l45) + 8) + 4));
                    gm_l36 = t347;
                    gm_t88rcucg1b7uk t348 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l45) + 8) + 8));
                    gm_l37 = t348;
                    gm_t88rcucg1b7uk t349 = gm_l36;
                    gm_t88rcucg1b7uk t350 = gm_l37;
                    gm_tqsk8dt6ib3qq t351;
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t351 + 0), t349);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t351 + 4), t350);
                    gm_l38 = t351;
                    void * t352 = (void *)((uint8_t *)&gm_l38);
                    uint64_t t353 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t354;
                    GM_ST(void *, (uint8_t *)&t354, (void *)(((uint8_t *)t352 + (uintptr_t)((uint64_t)0ULL) * 4)));
                    GM_ST(uintptr_t, (uint8_t *)&t354 + 8, (uintptr_t)(t353));
                    gm_l39 = t354;
                    gm_l40 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t355 = gm_l40;
                            uint64_t t356 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                            uint8_t t357 = (t355 < t356);
                            if (!t357) {
                                goto gm_lb42;
                            }
                            {
                                uint64_t t358 = gm_l40;
                                void * t359 = GM_LD(void *, ((uint8_t *)&gm_l39));
                                uint64_t t360 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                uint64_t t361 = gm_l40;
                                gm_t88rcucg1b7uk t362 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t359) + (uintptr_t)t361 * 4));
                                gm_tlcm4lvu3g1a8 t363;
                                GM_ST(uint32_t, (uint8_t *)&t363 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t363 + 0), t358);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t363 + 8), t362);
                                gm_l51 = t363;
                                {
                                    {
                                        uint64_t t364 = GM_LD(uint64_t, ((uint8_t *)&gm_l51));
                                        gm_l41 = t364;
                                        gm_t88rcucg1b7uk t365 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l51) + 8));
                                        gm_l42 = t365;
                                        uint64_t t366 = gm_l41;
                                        uint8_t t367 = ((t366 == ((uint64_t)1ULL)));
                                        if (t367) {
                                            void * t368 = gm_l2;
                                            gm_t9qkh0rsooc8d t369 = gm_l35;
                                            gm_b16_8 t370 = gm_f_len_op_symbol_2qoiciu(t369);
                                            gm_tnpifv20irnph t371;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t371 + 0), t370);
                                            gm_b0_1 t372 = gm_f_write_m28h1lv((void *)NULL, cx, NULL, t368, t371);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        void * t373 = gm_l0;
                                        void * t374 = GM_LD(void *, ((uint8_t *)t373));
                                        gm_t88rcucg1b7uk t375 = gm_l42;
                                        gm_f_kind_jcnt4hm((void *)&gm_l53, t374, GM_CONV(gm_csguankko4lmhd, t375));
                                        {
                                            {
                                                uint8_t t376 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                                                uint8_t t377 = (uint8_t)(t376 == ((uint8_t)22ULL));
                                                if (!t377) {
                                                    goto gm_lb48;
                                                }
                                                gm_l52 = ((uint8_t)1);
                                                goto gm_lb47;
                                            }
gm_lb48:;
                                            {
                                                gm_l52 = ((uint8_t)0);
                                                goto gm_lb47;
                                            }
gm_lb49:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 140, 20);
                                        }
gm_lb47:;
                                        uint8_t t378 = gm_l52;
                                        if (t378) {
                                            void * t379 = gm_l2;
                                            gm_b0_1 t380 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t379, ((uint8_t)40ULL));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t381 = gm_l0;
                                            gm_t88rcucg1b7uk t382 = gm_l42;
                                            gm_b0_1 t383 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t381, t382);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t384 = gm_l2;
                                            gm_b0_1 t385 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t384, ((uint8_t)41ULL));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        } else {
                                            void * t386 = gm_l0;
                                            gm_t88rcucg1b7uk t387 = gm_l42;
                                            gm_b0_1 t388 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t386, t387);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb45;
                                    }
gm_lb46:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 138, 13);
                                }
gm_lb45:;
                            }
gm_lb44:;
                            uint64_t t389 = gm_l40;
                            uint64_t r390; bool o391 = __builtin_add_overflow(t389, ((uint64_t)1ULL), &r390);
                            uint64_t t392 = r390;
                            gm_l40 = t392;
                        }
                    }
gm_lb42:;
                    goto gm_lb1;
                }
gm_lb41:;
            }
            {
                {
                    uint8_t t393 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t394 = (uint8_t)(t393 == ((uint8_t)21ULL));
                    if (!t394) {
                        goto gm_lb50;
                    }
                    memmove(((uint8_t *)&gm_l43), (((uint8_t *)&gm_l45) + 8), 32);
                    void * t395 = gm_l0;
                    void * t396 = (void *)((uint8_t *)&gm_l43);
                    gm_b0_1 t397 = gm_f_key_fr74f0n((void *)NULL, cx, NULL, t395, t396);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb50:;
                {
                    uint8_t t398 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t399 = (uint8_t)(t398 == ((uint8_t)24ULL));
                    if (!t399) {
                        goto gm_lb51;
                    }
                    gm_tnpifv20irnph t400 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l45) + 8));
                    gm_l44 = t400;
                    void * t401 = gm_l0;
                    void * t402 = (void *)((uint8_t *)&gm_l44);
                    gm_b0_1 t403 = gm_f_effects_mg3vf2a((void *)NULL, cx, NULL, t401, t402);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb51:;
                {
                    uint8_t t404 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t405 = (uint8_t)(t404 == ((uint8_t)25ULL));
                    if (!t405) {
                        goto gm_lb52;
                    }
                    void * t406 = gm_l2;
                    gm_b16_8 t407;
                    GM_ST(void *, (uint8_t *)&t407, (void *)(gm_sic5vsema0r36));
                    GM_ST(uintptr_t, (uint8_t *)&t407 + 8, (uintptr_t)(7));
                    gm_b0_1 t408 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t406, t407);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb52:;
                {
                    uint8_t t409 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t410 = (uint8_t)(t409 == ((uint8_t)23ULL));
                    if (!t410) {
                        goto gm_lb53;
                    }
                    void * t411 = gm_l2;
                    gm_b16_8 t412;
                    GM_ST(void *, (uint8_t *)&t412, (void *)(gm_s4imhc4v1tf2p));
                    GM_ST(uintptr_t, (uint8_t *)&t412 + 8, (uintptr_t)(9));
                    gm_b0_1 t413 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t411, t412);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb53:;
                {
                    uint8_t t414 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                    uint8_t t415 = (uint8_t)(t414 == ((uint8_t)26ULL));
                    if (!t415) {
                        goto gm_lb54;
                    }
                    void * t416 = gm_l2;
                    gm_b16_8 t417;
                    GM_ST(void *, (uint8_t *)&t417, (void *)(gm_scp1b2sk2nlmr));
                    GM_ST(uintptr_t, (uint8_t *)&t417 + 8, (uintptr_t)(7));
                    gm_b0_1 t418 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t416, t417);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb54:;
                gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 55, 5);
            }
        }
gm_lb1:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_effect_ref_6sjtehp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_effect_ref_6sjtehp F;
    void * gm_l0; /* p */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK(&F, 184u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t6 = gm_l1;
            uint32_t t7 = GM_LD(uint32_t, ((uint8_t *)t6));
            uint8_t t8 = ((t7 == ((uint32_t)0ULL)));
            if (!t8) {
                goto gm_lb2;
            }
            void * t9 = gm_l1;
            uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
            uint8_t t11 = (t10 > ((uint64_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            {
                {
                    void * t12 = gm_l1;
                    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 8));
                    uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t14, gm_srcp2qdr7uqsmui, 190, 24);
                    uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)t13) + (uintptr_t)((uint64_t)0ULL) * 40) + 0));
                    uint8_t t16 = (uint8_t)(t15 == ((uint8_t)0ULL));
                    if (!t16) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t17 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t13) + (uintptr_t)((uint64_t)0ULL) * 40) + 8));
                    gm_l2 = t17;
                    void * t18 = gm_l0;
                    gm_t88rcucg1b7uk t19 = gm_l2;
                    gm_b0_1 t20 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t18, t19);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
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
    void * t21 = gm_l0;
    void * t22 = GM_LD(void *, (((uint8_t *)t21) + 8));
    void * t23 = gm_l0;
    void * t24 = GM_LD(void *, ((uint8_t *)t23));
    void * t25 = gm_l1;
    uint32_t t26 = GM_LD(uint32_t, ((uint8_t *)t25));
    gm_b16_8 t27 = gm_f_effect_name_prpp0ip(t24, t26);
    gm_b0_1 t28 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t22, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t29 = gm_l0;
    void * t30 = gm_l1;
    gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t30) + 8));
    gm_b0_1 t32 = gm_f_args_881ap90((void *)NULL, cx, NULL, t29, t31);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_effects_mg3vf2a(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_effects_mg3vf2a F;
    void * gm_l0; /* p */
    void * gm_l1; /* set */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    gm_tiilmfd16v3fc gm_l5; /* e */
    GM_STACK_CHECK(&F, 331u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t4f5fr60fo50r gm_l6;
    void * t7 = gm_l1;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
    uint8_t t9 = ((t8 == ((uint64_t)0ULL)));
    if (t9) {
        void * t10 = gm_l0;
        void * t11 = GM_LD(void *, (((uint8_t *)t10) + 8));
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(gm_sbvutvpa8pe3d));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(2));
        gm_b0_1 t13 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t14 = gm_l1;
    gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)t14));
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
                    gm_tiilmfd16v3fc t23 = GM_LD(gm_tiilmfd16v3fc, (((uint8_t *)t20) + (uintptr_t)t22 * 24));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l6 + 0), t19);
                    GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l6 + 8), t23);
                }
                {
                    {
                        uint64_t t24 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l4 = t24;
                        memmove(((uint8_t *)&gm_l5), (((uint8_t *)&gm_l6) + 8), 24);
                        uint64_t t25 = gm_l4;
                        uint8_t t26 = (t25 > ((uint64_t)0ULL));
                        if (t26) {
                            void * t27 = gm_l0;
                            void * t28 = GM_LD(void *, (((uint8_t *)t27) + 8));
                            gm_b16_8 t29;
                            GM_ST(void *, (uint8_t *)&t29, (void *)(gm_s0m0qaokk51g0));
                            GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(3));
                            gm_b0_1 t30 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t28, t29);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t31 = gm_l0;
                        void * t32 = (void *)((uint8_t *)&gm_l5);
                        gm_b0_1 t33 = gm_f_effect_ref_6sjtehp((void *)NULL, cx, NULL, t31, t32);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 182, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t34 = gm_l3;
            uint64_t r35; bool o36 = __builtin_add_overflow(t34, ((uint64_t)1ULL), &r35);
            uint64_t t37 = r35;
            gm_l3 = t37;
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_empty_set_3vntabf(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_empty_set_3vntabf F;
    void * gm_l0; /* p */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tnpifv20irnph gm_l3; /* set */
    GM_STACK_CHECK_SHALLOW(&F, 143u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l4;
    uint8_t gm_l5;
    gm_t53at80pfdus3 gm_l6;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t8 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 8));
            gm_l2 = t8;
            {
                {
                    void * t9 = gm_l0;
                    void * t10 = GM_LD(void *, ((uint8_t *)t9));
                    gm_t88rcucg1b7uk t11 = gm_l2;
                    gm_f_kind_jcnt4hm((void *)&gm_l6, t10, GM_CONV(gm_csguankko4lmhd, t11));
                    uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t13 = (uint8_t)(t12 == ((uint8_t)24ULL));
                    if (!t13) {
                        goto gm_lb4;
                    }
                    gm_tnpifv20irnph t14 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l6) + 8));
                    gm_l3 = t14;
                    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint8_t t16 = ((t15 == ((uint64_t)0ULL)));
                    F.ret = t16;
                    goto gm_fret;
                    gm_l5 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb4:;
                F.ret = ((uint8_t)0);
                goto gm_fret;
                gm_l5 = ((uint8_t)0);
            }
gm_lb3:;
            uint8_t t17 = gm_l5;
            gm_l4 = t17;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l4 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t18 = gm_l4;
    F.ret = t18;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_is_empty_set_3vntabf_c(void * a0, gm_toa2vhe3l4hfr a1) { return gm_f_is_empty_set_3vntabf(a0, &a1); }
__attribute__((aligned(4))) gm_b0_1 gm_f_key_fr74f0n(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_key_fr74f0n F;
    void * gm_l0; /* p */
    void * gm_l1; /* k */
    void * gm_l2; /* out */
    gm_b16_8 gm_l3; /* name */
    gm_b16_8 gm_l4; /* s */
    gm_t88rcucg1b7uk gm_l5; /* t */
    gm_b16_8 gm_l6; /* b */
    uint8_t gm_l7; /* signed */
    uint16_t gm_l8; /* bits */
    uint64_t gm_l9; /* raw */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    uint8_t gm_l13; /* c */
    GM_STACK_CHECK(&F, 869u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t53at80pfdus3 gm_l14;
    gm_b16_8 gm_l15;
    gm_tf5srh4mp4b3i gm_l16;
    void * t25 = gm_l0;
    void * t26 = GM_LD(void *, (((uint8_t *)t25) + 8));
    gm_l2 = t26;
    void * t27 = gm_l1;
    {
        {
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t27) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)1ULL));
            if (!t29) {
                goto gm_lb2;
            }
            gm_b16_8 t30 = GM_LD(gm_b16_8, ((((uint8_t *)t27) + 8) + 8));
            gm_l3 = t30;
            void * t31 = gm_l2;
            gm_b16_8 t32 = gm_l3;
            gm_b0_1 t33 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t31, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)t27) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)2ULL));
            if (!t35) {
                goto gm_lb3;
            }
            void * t36 = gm_l2;
            gm_b16_8 t37;
            GM_ST(void *, (uint8_t *)&t37, (void *)(gm_squedv51820an));
            GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(4));
            gm_b0_1 t38 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t36, t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)t27) + 0));
            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)3ULL));
            if (!t40) {
                goto gm_lb4;
            }
            gm_b16_8 t41 = GM_LD(gm_b16_8, (((uint8_t *)t27) + 8));
            gm_l4 = t41;
            gm_b16_8 t42 = gm_l4;
            void * t43 = gm_l2;
            gm_b0_1 t44 = gm_f_write_debug_string_pns0400((void *)NULL, cx, NULL, t42, t43);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)t27) + 0));
            uint8_t t46 = (uint8_t)(t45 == ((uint8_t)0ULL));
            if (!t46) {
                goto gm_lb5;
            }
            gm_t88rcucg1b7uk t47 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t27) + 8));
            gm_l5 = t47;
            gm_b16_8 t48 = GM_LD(gm_b16_8, ((((uint8_t *)t27) + 8) + 8));
            gm_l6 = t48;
            void * t49 = gm_l0;
            void * t50 = GM_LD(void *, ((uint8_t *)t49));
            gm_t88rcucg1b7uk t51 = gm_l5;
            gm_f_kind_jcnt4hm((void *)&gm_l14, t50, GM_CONV(gm_csguankko4lmhd, t51));
            {
                {
                    uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                    uint8_t t53 = (uint8_t)(t52 == ((uint8_t)0ULL));
                    if (!t53) {
                        goto gm_lb7;
                    }
                    uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 8));
                    gm_l7 = t54;
                    gm_b16_8 t55 = gm_l6;
                    uint8_t t56 = gm_l7;
                    void * t57 = gm_l2;
                    gm_b0_1 t58 = gm_f_write_int_lq1ktof((void *)NULL, cx, NULL, t55, t56, t57);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                    uint8_t t60 = (uint8_t)(t59 == ((uint8_t)1ULL));
                    if (!t60) {
                        goto gm_lb8;
                    }
                    gm_b16_8 t61 = gm_l6;
                    void * t62 = gm_l2;
                    gm_b0_1 t63 = gm_f_write_int_lq1ktof((void *)NULL, cx, NULL, t61, ((uint8_t)0), t62);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb6;
                }
gm_lb8:;
                {
                    uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                    uint8_t t65 = (uint8_t)(t64 == ((uint8_t)2ULL));
                    if (!t65) {
                        goto gm_lb9;
                    }
                    gm_b16_8 t66 = gm_l6;
                    void * t67 = gm_l2;
                    gm_b0_1 t68 = gm_f_write_int_lq1ktof((void *)NULL, cx, NULL, t66, ((uint8_t)1), t67);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb6;
                }
gm_lb9:;
                {
                    uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                    uint8_t t70 = (uint8_t)(t69 == ((uint8_t)4ULL));
                    if (!t70) {
                        goto gm_lb10;
                    }
                    void * t71 = gm_l2;
                    {
                        {
                            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint8_t t73 = (t72 > ((uint64_t)0ULL));
                            if (!t73) {
                                goto gm_lb12;
                            }
                            void * t74 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)t74) + (uintptr_t)((uint64_t)0ULL) * 1));
                            uint8_t t77 = ((t76 == ((uint8_t)1ULL)));
                            if (!t77) {
                                goto gm_lb12;
                            }
                            gm_b16_8 t78;
                            GM_ST(void *, (uint8_t *)&t78, (void *)(gm_sehko5bb96s6p));
                            GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(4));
                            gm_l15 = t78;
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_b16_8 t79;
                        GM_ST(void *, (uint8_t *)&t79, (void *)(gm_sogehh8t1m7tn));
                        GM_ST(uintptr_t, (uint8_t *)&t79 + 8, (uintptr_t)(5));
                        gm_l15 = t79;
                    }
gm_lb11:;
                    gm_b16_8 t80 = gm_l15;
                    gm_b0_1 t81 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t71, t80);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb6;
                }
gm_lb10:;
                {
                    uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                    uint8_t t83 = (uint8_t)(t82 == ((uint8_t)3ULL));
                    if (!t83) {
                        goto gm_lb13;
                    }
                    uint16_t t84 = GM_LD(uint16_t, (((uint8_t *)&gm_l14) + 8));
                    gm_l8 = t84;
                    gm_l9 = ((uint64_t)0ULL);
                    gm_b16_8 t85 = gm_l6;
                    gm_l10 = t85;
                    gm_l11 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t86 = gm_l11;
                            uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint8_t t88 = (t86 < t87);
                            if (!t88) {
                                goto gm_lb14;
                            }
                            {
                                uint64_t t89 = gm_l11;
                                void * t90 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint64_t t92 = gm_l11;
                                uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)t90) + (uintptr_t)t92 * 1));
                                gm_tf5srh4mp4b3i t94;
                                GM_ST(uint8_t, (uint8_t *)&t94 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t94 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t94 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t94 + 0), t89);
                                GM_ST(uint8_t, ((uint8_t *)&t94 + 8), t93);
                                gm_l16 = t94;
                                {
                                    {
                                        uint64_t t95 = GM_LD(uint64_t, ((uint8_t *)&gm_l16));
                                        gm_l12 = t95;
                                        uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 8));
                                        gm_l13 = t96;
                                        uint64_t t97 = gm_l9;
                                        uint8_t t98 = gm_l13;
                                        uint64_t t99 = (uint64_t)t98;
                                        uint64_t t100 = gm_l12;
                                        uint64_t r101; bool o102 = __builtin_mul_overflow(t100, ((uint64_t)8ULL), &r101);
                                        if (o102) gm_trap("integer overflow in `*`", gm_srcp2qdr7uqsmui, 236, 69);
                                        uint64_t t103 = r101;
                                        uint64_t t104 = (uint64_t)t103;
                                        unsigned __int128 n105 = (unsigned __int128)t104;
                                        if (n105 >= 64) gm_trap_shift((uint64_t)n105, "u64", gm_srcp2qdr7uqsmui, 236, 55);
                                        uint64_t r106 = (uint64_t)((uint64_t)t99 << (int)n105);
                                        bool o107 = (uint64_t)(r106 >> (int)n105) != t99;
                                        if (o107) gm_trap("integer overflow in `<<`", gm_srcp2qdr7uqsmui, 236, 55);
                                        uint64_t t108 = r106;
                                        uint64_t t109 = (uint64_t)(t97 | t108);
                                        gm_l9 = t109;
                                        goto gm_lb17;
                                    }
gm_lb18:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 236, 21);
                                }
gm_lb17:;
                            }
gm_lb16:;
                            uint64_t t110 = gm_l11;
                            uint64_t r111; bool o112 = __builtin_add_overflow(t110, ((uint64_t)1ULL), &r111);
                            uint64_t t113 = r111;
                            gm_l11 = t113;
                        }
                    }
gm_lb14:;
                    {
                        {
                            uint16_t t114 = gm_l8;
                            uint8_t t115 = ((t114 == ((uint16_t)64ULL)));
                            if (!t115) {
                                goto gm_lb20;
                            }
                            uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint8_t t117 = ((t116 == ((uint64_t)8ULL)));
                            if (!t117) {
                                goto gm_lb20;
                            }
                            uint64_t t118 = gm_l9;
                            double t119;
                            memset(&t119, 0, sizeof t119); memcpy(&t119, ((uint8_t *)&t118), sizeof t119 < 8 ? sizeof t119 : 8);
                            void * t120 = gm_l2;
                            gm_b0_1 t121 = gm_f_write_float_7p0icl6((void *)NULL, cx, NULL, t119, t120);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb19;
                        }
gm_lb20:;
                        {
                            {
                                uint16_t t122 = gm_l8;
                                uint8_t t123 = ((t122 == ((uint16_t)32ULL)));
                                if (!t123) {
                                    goto gm_lb22;
                                }
                                uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                uint8_t t125 = ((t124 == ((uint64_t)4ULL)));
                                if (!t125) {
                                    goto gm_lb22;
                                }
                                uint64_t t126 = gm_l9;
                                uint32_t t127 = (uint32_t)t126;
                                float t128;
                                memset(&t128, 0, sizeof t128); memcpy(&t128, ((uint8_t *)&t127), sizeof t128 < 4 ? sizeof t128 : 4);
                                double t129 = (double)t128;
                                void * t130 = gm_l2;
                                gm_b0_1 t131 = gm_f_write_float_7p0icl6((void *)NULL, cx, NULL, t129, t130);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb21;
                            }
gm_lb22:;
                            void * t132 = gm_l0;
                            gm_t88rcucg1b7uk t133 = gm_l5;
                            gm_b0_1 t134 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t132, t133);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t135 = gm_l2;
                            gm_b16_8 t136;
                            GM_ST(void *, (uint8_t *)&t136, (void *)(gm_s15tjb1oda5hu));
                            GM_ST(uintptr_t, (uint8_t *)&t136 + 8, (uintptr_t)(5));
                            gm_b0_1 t137 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t135, t136);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
gm_lb21:;
                    }
gm_lb19:;
                    goto gm_lb6;
                }
gm_lb13:;
                {
                    void * t138 = gm_l0;
                    gm_t88rcucg1b7uk t139 = gm_l5;
                    gm_b0_1 t140 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t138, t139);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t141 = gm_l2;
                    gm_b16_8 t142;
                    GM_ST(void *, (uint8_t *)&t142, (void *)(gm_s15tjb1oda5hu));
                    GM_ST(uintptr_t, (uint8_t *)&t142 + 8, (uintptr_t)(5));
                    gm_b0_1 t143 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t141, t142);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb6;
                }
gm_lb23:;
                gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 229, 13);
            }
gm_lb6:;
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 224, 5);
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
inline __attribute__((aligned(4))) int64_t gm_f_parse_exponent_4uekfcv(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_parse_exponent_4uekfcv F;
    gm_b16_8 gm_l0; /* t */
    uint8_t gm_l1; /* negative */
    int64_t gm_l2; /* v */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint8_t gm_l5; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 248u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l6;
    int64_t gm_l7;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t10 = (t9 > ((uint64_t)0ULL));
    if (t10) {
        void * t11 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)t11) + (uintptr_t)((uint64_t)0ULL) * 1));
        uint8_t t14 = ((t13 == ((uint8_t)45ULL)));
        gm_l6 = t14;
    } else {
        gm_l6 = ((uint8_t)0);
    }
    uint8_t t15 = gm_l6;
    gm_l1 = t15;
    gm_l2 = ((int64_t)0LL);
    gm_b16_8 t16 = gm_l0;
    gm_l3 = t16;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t17 = gm_l4;
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t19 = (t17 < t18);
            if (!t19) {
                goto gm_lb1;
            }
            {
                void * t20 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t22 = gm_l4;
                {
                    {
                        uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)t20) + (uintptr_t)t22 * 1));
                        gm_l5 = t23;
                        {
                            {
                                uint8_t t24 = gm_l5;
                                uint8_t t25 = (t24 >= ((uint8_t)48ULL));
                                if (!t25) {
                                    goto gm_lb7;
                                }
                                uint8_t t26 = gm_l5;
                                uint8_t t27 = (t26 <= ((uint8_t)57ULL));
                                if (!t27) {
                                    goto gm_lb7;
                                }
                                int64_t t28 = gm_l2;
                                int64_t r29; bool o30 = __builtin_mul_overflow(t28, ((int64_t)10LL), &r29);
                                if (o30) gm_trap("integer overflow in `*`", gm_srcp2qdr7uqsmui, 306, 40);
                                int64_t t31 = r29;
                                uint8_t t32 = gm_l5;
                                uint8_t r33; bool o34 = __builtin_sub_overflow(t32, ((uint8_t)48ULL), &r33);
                                if (o34) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 306, 53);
                                uint8_t t35 = r33;
                                int64_t t36 = (int64_t)t35;
                                int64_t r37; bool o38 = __builtin_add_overflow(t31, t36, &r37);
                                if (o38) gm_trap("integer overflow in `+`", gm_srcp2qdr7uqsmui, 306, 40);
                                int64_t t39 = r37;
                                gm_l2 = t39;
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 305, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t40 = gm_l4;
            uint64_t r41; bool o42 = __builtin_add_overflow(t40, ((uint64_t)1ULL), &r41);
            uint64_t t43 = r41;
            gm_l4 = t43;
        }
    }
gm_lb1:;
    uint8_t t44 = gm_l1;
    if (t44) {
        int64_t t45 = gm_l2;
        if (t45 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 308, 26);
        int64_t t46 = (int64_t)((uint64_t)0 - (uint64_t)t45);
        gm_l7 = t46;
    } else {
        int64_t t47 = gm_l2;
        gm_l7 = t47;
    }
    int64_t t48 = gm_l7;
    F.ret = t48;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) gm_cs32e03j420uj1 gm_f_printer_h7jigd7_c(void * a0, void * a1) { gm_tmm67r2c94d5j gm_r; gm_f_printer_h7jigd7(&gm_r, a0, a1); return GM_CONV(gm_cs32e03j420uj1, gm_r); }
extern __attribute__((aligned(4))) gm_b16_8 gm_f_show_effects_vieja9u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_sig_uguln8a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_sig_uguln8a F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* head */
    void * gm_l2; /* sig */
    void * gm_l3; /* out */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    gm_t88rcucg1b7uk gm_l7; /* t */
    GM_STACK_CHECK(&F, 494u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlcm4lvu3g1a8 gm_l8;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 8));
    gm_l3 = t8;
    void * t9 = gm_l2;
    uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t9) + 40));
    if (t10) {
        void * t11 = gm_l3;
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(gm_sb7t8ia5pj1l5));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(18));
        gm_b0_1 t13 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t14 = gm_l3;
    gm_b16_8 t15 = gm_l1;
    gm_tnpifv20irnph t16;
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t15);
    gm_b0_1 t17 = gm_f_write_e9824eu((void *)NULL, cx, NULL, t14, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t18 = gm_l2;
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)t18));
    gm_l4 = t19;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l5;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                uint64_t t23 = gm_l5;
                void * t24 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t26 = gm_l5;
                gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t24) + (uintptr_t)t26 * 4));
                gm_tlcm4lvu3g1a8 t28;
                GM_ST(uint32_t, (uint8_t *)&t28 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t28 + 0), t23);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t28 + 8), t27);
                gm_l8 = t28;
                {
                    {
                        uint64_t t29 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
                        gm_l6 = t29;
                        gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l8) + 8));
                        gm_l7 = t30;
                        uint64_t t31 = gm_l6;
                        uint8_t t32 = (t31 > ((uint64_t)0ULL));
                        if (t32) {
                            void * t33 = gm_l3;
                            gm_b16_8 t34;
                            GM_ST(void *, (uint8_t *)&t34, (void *)(gm_sg5gdnrith2i6));
                            GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(2));
                            gm_b0_1 t35 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t33, t34);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t36 = gm_l0;
                        gm_t88rcucg1b7uk t37 = gm_l7;
                        gm_b0_1 t38 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t36, t37);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 161, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t39 = gm_l5;
            uint64_t r40; bool o41 = __builtin_add_overflow(t39, ((uint64_t)1ULL), &r40);
            uint64_t t42 = r40;
            gm_l5 = t42;
        }
    }
gm_lb1:;
    void * t43 = gm_l3;
    gm_b0_1 t44 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t43, ((uint8_t)41ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t45 = gm_l0;
    void * t46 = GM_LD(void *, ((uint8_t *)t45));
    void * t47 = gm_l2;
    gm_t88rcucg1b7uk t48 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t47) + 16));
    uint8_t t49 = gm_f_is_unit_n83ttnb(t46, GM_CONV(gm_csguankko4lmhd, t48));
    uint8_t t50 = (uint8_t)!t49;
    if (t50) {
        void * t51 = gm_l3;
        gm_b16_8 t52;
        GM_ST(void *, (uint8_t *)&t52, (void *)(gm_sdbvaa960ee0f));
        GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(4));
        gm_b0_1 t53 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t51, t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t54 = gm_l0;
        void * t55 = gm_l2;
        gm_t88rcucg1b7uk t56 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t55) + 16));
        gm_b0_1 t57 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t54, t56);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t58 = gm_l2;
    uint64_t t59 = GM_LD(uint64_t, ((((uint8_t *)t58) + 24) + 8));
    uint8_t t60 = (t59 > ((uint64_t)0ULL));
    if (t60) {
        void * t61 = gm_l3;
        gm_b16_8 t62;
        GM_ST(void *, (uint8_t *)&t62, (void *)(gm_s5j8t1cg2erp9));
        GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(7));
        gm_b0_1 t63 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t61, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t64 = gm_l0;
        void * t65 = gm_l2;
        void * t66 = (void *)(((uint8_t *)t65) + 24);
        gm_b0_1 t67 = gm_f_effects_mg3vf2a((void *)NULL, cx, NULL, t64, t66);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_ty_vka2r8h F;
    void * gm_l0; /* p */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    uint32_t gm_l2; /* left */
    GM_STACK_CHECK(&F, 154u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, (((uint8_t *)t2) + 16));
    uint8_t t4 = ((t3 == ((uint32_t)0ULL)));
    if (t4) {
        gm_l2 = ((uint32_t)300ULL);
    } else {
        void * t5 = gm_l0;
        uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t5) + 20));
        gm_l2 = t6;
    }
    uint32_t t7 = gm_l2;
    uint8_t t8 = ((t7 == ((uint32_t)0ULL)));
    if (t8) {
        void * t9 = gm_l0;
        void * t10 = GM_LD(void *, (((uint8_t *)t9) + 8));
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_soqt3jnmovq5l));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(3));
        gm_b0_1 t12 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    void * t14 = gm_l0;
    uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t14) + 16));
    uint32_t r16; bool o17 = __builtin_add_overflow(t15, ((uint32_t)1ULL), &r16);
    if (o17) gm_trap("integer overflow in `+`", gm_srcp2qdr7uqsmui, 47, 5);
    uint32_t t18 = r16;
    GM_ST(uint32_t, (((uint8_t *)t13) + 16), t18);
    void * t19 = gm_l0;
    uint32_t t20 = gm_l2;
    uint32_t r21; bool o22 = __builtin_sub_overflow(t20, ((uint32_t)1ULL), &r21);
    if (o22) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 48, 14);
    uint32_t t23 = r21;
    GM_ST(uint32_t, (((uint8_t *)t19) + 20), t23);
    void * t24 = gm_l0;
    gm_t88rcucg1b7uk t25 = gm_l1;
    gm_b0_1 t26 = gm_f_components_dvsj2j9((void *)NULL, cx, NULL, t24, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t27 = gm_l0;
    void * t28 = gm_l0;
    uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)t28) + 16));
    uint32_t r30; bool o31 = __builtin_sub_overflow(t29, ((uint32_t)1ULL), &r30);
    if (o31) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 50, 5);
    uint32_t t32 = r30;
    GM_ST(uint32_t, (((uint8_t *)t27) + 16), t32);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_write_debug_string_pns0400(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_write_debug_string_pns0400 F;
    gm_b16_8 gm_l0; /* s */
    void * gm_l1; /* out */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 320u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l5;
    void * t15 = gm_l1;
    gm_b0_1 t16 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t15, ((uint8_t)34ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t17 = gm_l0;
    gm_l2 = t17;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l3;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t23 = gm_l3;
                {
                    {
                        uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)t21) + (uintptr_t)t23 * 1));
                        gm_l4 = t24;
                        {
                            {
                                uint8_t t25 = gm_l4;
                                uint8_t t26 = ((t25 == ((uint8_t)34ULL)));
                                if (!t26) {
                                    goto gm_lb7;
                                }
                                void * t27 = gm_l1;
                                gm_b16_8 t28;
                                GM_ST(void *, (uint8_t *)&t28, (void *)(gm_smee1janbl2t9));
                                GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(2));
                                gm_b0_1 t29 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t27, t28);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t30 = gm_l4;
                                uint8_t t31 = ((t30 == ((uint8_t)92ULL)));
                                if (!t31) {
                                    goto gm_lb8;
                                }
                                void * t32 = gm_l1;
                                gm_b16_8 t33;
                                GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s3p8gug7bvl1p));
                                GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(2));
                                gm_b0_1 t34 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t32, t33);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t35 = gm_l4;
                                uint8_t t36 = ((t35 == ((uint8_t)10ULL)));
                                if (!t36) {
                                    goto gm_lb9;
                                }
                                void * t37 = gm_l1;
                                gm_b16_8 t38;
                                GM_ST(void *, (uint8_t *)&t38, (void *)(gm_s6gt8b7hsisgu));
                                GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(2));
                                gm_b0_1 t39 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t37, t38);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb9:;
                            {
                                uint8_t t40 = gm_l4;
                                uint8_t t41 = ((t40 == ((uint8_t)13ULL)));
                                if (!t41) {
                                    goto gm_lb10;
                                }
                                void * t42 = gm_l1;
                                gm_b16_8 t43;
                                GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s9cb6j5ok7bdk));
                                GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(2));
                                gm_b0_1 t44 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t42, t43);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb10:;
                            {
                                uint8_t t45 = gm_l4;
                                uint8_t t46 = ((t45 == ((uint8_t)9ULL)));
                                if (!t46) {
                                    goto gm_lb11;
                                }
                                void * t47 = gm_l1;
                                gm_b16_8 t48;
                                GM_ST(void *, (uint8_t *)&t48, (void *)(gm_s22g482qk7a40));
                                GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(2));
                                gm_b0_1 t49 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t47, t48);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                uint8_t t50 = gm_l4;
                                uint8_t t51 = ((t50 == ((uint8_t)0ULL)));
                                if (!t51) {
                                    goto gm_lb12;
                                }
                                void * t52 = gm_l1;
                                gm_b16_8 t53;
                                GM_ST(void *, (uint8_t *)&t53, (void *)(gm_s2v5amvfkfoll));
                                GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(2));
                                gm_b0_1 t54 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t52, t53);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb12:;
                            {
                                uint8_t t55 = gm_l4;
                                uint8_t t56 = (t55 < ((uint8_t)32ULL));
                                if (t56) {
                                    gm_l5 = ((uint8_t)1);
                                } else {
                                    uint8_t t57 = gm_l4;
                                    uint8_t t58 = ((t57 == ((uint8_t)127ULL)));
                                    gm_l5 = t58;
                                }
                                uint8_t t59 = gm_l5;
                                if (t59) {
                                    void * t60 = gm_l1;
                                    uint8_t t61 = gm_l4;
                                    gm_t9qkh0rsooc8d t62;
                                    GM_ST(uint8_t, ((uint8_t *)&t62 + 0), t61);
                                    gm_b0_1 t63 = gm_f_write_kki8q0t((void *)NULL, cx, NULL, t60, t62);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                } else {
                                    void * t64 = gm_l1;
                                    uint8_t t65 = gm_l4;
                                    gm_b0_1 t66 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t64, t65);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 342, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 341, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t67 = gm_l3;
            uint64_t r68; bool o69 = __builtin_add_overflow(t67, ((uint64_t)1ULL), &r68);
            uint64_t t70 = r68;
            gm_l3 = t70;
        }
    }
gm_lb1:;
    void * t71 = gm_l1;
    gm_b0_1 t72 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t71, ((uint8_t)34ULL));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_write_float_7p0icl6(void *env, gm_node *cx, gm_node *inst, double a0, void * a1) {
    struct gm_fr_write_float_7p0icl6 F;
    double gm_l0; /* x */
    void * gm_l1; /* out */
    gm_b16_8 gm_l2; /* text */
    uint64_t gm_l3; /* e */
    gm_b16_8 gm_l4; /* mantissa */
    int64_t gm_l5; /* exp */
    uint8_t gm_l6; /* negative */
    int64_t gm_l8; /* point */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    uint8_t gm_l12; /* c */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* k */
    GM_STACK_CHECK(&F, 1464u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l18;
    gm_tf5srh4mp4b3i gm_l19;
    uint8_t gm_l20;
    gm_tf5srh4mp4b3i gm_l21;
    {
        {
            double t19 = gm_l0;
            double t20 = gm_l0;
            double t21 = (t19 - t20);
            uint8_t t22 = (!(t21 == ((double)0e0)));
            if (!t22) {
                goto gm_lb2;
            }
            double t23 = gm_l0;
            double t24 = gm_l0;
            uint8_t t25 = ((t23 == t24));
            if (!t25) {
                goto gm_lb2;
            }
            void * t26 = gm_l1;
            double t27 = gm_l0;
            uint8_t t28 = (t27 < ((double)0e0));
            if (t28) {
                gm_b16_8 t29;
                GM_ST(void *, (uint8_t *)&t29, (void *)(gm_segch6a5dme9u));
                GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(4));
                gm_l18 = t29;
            } else {
                gm_b16_8 t30;
                GM_ST(void *, (uint8_t *)&t30, (void *)(gm_sns75reqq32d2));
                GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(3));
                gm_l18 = t30;
            }
            gm_b16_8 t31 = gm_l18;
            gm_b0_1 t32 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t26, t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    double t33 = gm_l0;
    double t34 = gm_l0;
    uint8_t t35 = (!(t33 == t34));
    if (t35) {
        void * t36 = gm_l1;
        gm_b16_8 t37;
        GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s0lrfrtvffhu7));
        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(3));
        gm_b0_1 t38 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t36, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    double t39 = gm_l0;
    gm_tidu2er0d7h95 t40;
    GM_ST(double, ((uint8_t *)&t40 + 0), t39);
    gm_b16_8 t41 = gm_f_format_gu67n99((void *)NULL, cx, NULL, t40);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t41;
    gm_b16_8 t42 = gm_l2;
    gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
    gm_tf5srh4mp4b3i t44 = gm_f_index_of_hdeg351(t43, ((uint8_t)101ULL));
    gm_l19 = t44;
    uint8_t t45 = (uint8_t)((((uint8_t *)&gm_l19))[8] != 0);
    if (t45) {
        uint64_t t46 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
        gm_l3 = t46;
    } else {
        void * t47 = gm_l1;
        gm_b16_8 t48 = gm_l2;
        gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&t48));
        gm_b0_1 t50 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t47, t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t51 = GM_LD(void *, ((uint8_t *)&gm_l2));
    uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t53 = gm_l3;
    uint64_t t54 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t55 = (uintptr_t)t53;
    if (t54 > t55 || t55 > (uintptr_t)t52) gm_trap_slice(t54, t55, t52, gm_srcp2qdr7uqsmui, 271, 17);
    uint64_t t56 = ((uintptr_t)t53) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t57;
    GM_ST(void *, (uint8_t *)&t57, (void *)(((uint8_t *)t51 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(t56));
    gm_l4 = t57;
    void * t58 = GM_LD(void *, ((uint8_t *)&gm_l2));
    uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t60 = gm_l3;
    uint64_t r61; bool o62 = __builtin_add_overflow(t60, ((uint64_t)1ULL), &r61);
    if (o62) gm_trap("integer overflow in `+`", gm_srcp2qdr7uqsmui, 272, 32);
    uint64_t t63 = r61;
    uint64_t t64 = (uintptr_t)t63;
    uint64_t t65 = (uintptr_t)t59;
    if (t64 > t65 || t65 > (uintptr_t)t59) gm_trap_slice(t64, t65, t59, gm_srcp2qdr7uqsmui, 272, 27);
    uint64_t t66 = ((uintptr_t)t59) - (uintptr_t)t63;
    gm_b16_8 t67;
    GM_ST(void *, (uint8_t *)&t67, (void *)(((uint8_t *)t58 + (uintptr_t)t63 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(t66));
    gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&t67));
    int64_t t69 = gm_f_parse_exponent_4uekfcv(t68);
    gm_l5 = t69;
    uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint8_t t71 = (t70 > ((uint64_t)0ULL));
    if (t71) {
        void * t72 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)t72) + (uintptr_t)((uint64_t)0ULL) * 1));
        uint8_t t75 = ((t74 == ((uint8_t)45ULL)));
        gm_l20 = t75;
    } else {
        gm_l20 = ((uint8_t)0);
    }
    uint8_t t76 = gm_l20;
    gm_l6 = t76;
    uint8_t t77 = gm_l6;
    if (t77) {
        void * t78 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t80 = (uintptr_t)((uint64_t)1ULL);
        uint64_t t81 = (uintptr_t)t79;
        if (t80 > t81 || t81 > (uintptr_t)t79) gm_trap_slice(t80, t81, t79, gm_srcp2qdr7uqsmui, 274, 30);
        uint64_t t82 = ((uintptr_t)t79) - (uintptr_t)((uint64_t)1ULL);
        gm_b16_8 t83;
        GM_ST(void *, (uint8_t *)&t83, (void *)(((uint8_t *)t78 + (uintptr_t)((uint64_t)1ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(t82));
        gm_l4 = t83;
    }
    gm_trqfvmjtt4sij t84;
    gm_f_list_uvfu1k1((void *)&t84, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l7 = t84;
    uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    if (!((uint64_t)(t85) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcp2qdr7uqsmui, 276, 18);
    int64_t t86 = (int64_t)t85;
    gm_l8 = t86;
    gm_b16_8 t87 = gm_l4;
    gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&t87));
    gm_l9 = t88;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t89 = gm_l10;
            uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t91 = (t89 < t90);
            if (!t91) {
                goto gm_lb3;
            }
            {
                uint64_t t92 = gm_l10;
                void * t93 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t95 = gm_l10;
                uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)t93) + (uintptr_t)t95 * 1));
                gm_tf5srh4mp4b3i t97;
                GM_ST(uint8_t, (uint8_t *)&t97 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t97 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t97 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t97 + 0), t92);
                GM_ST(uint8_t, ((uint8_t *)&t97 + 8), t96);
                gm_l21 = t97;
                {
                    {
                        uint64_t t98 = GM_LD(uint64_t, ((uint8_t *)&gm_l21));
                        gm_l11 = t98;
                        uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 8));
                        gm_l12 = t99;
                        uint8_t t100 = gm_l12;
                        uint8_t t101 = ((t100 == ((uint8_t)46ULL)));
                        if (t101) {
                            uint64_t t102 = gm_l11;
                            if (!((uint64_t)(t102) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcp2qdr7uqsmui, 279, 21);
                            int64_t t103 = (int64_t)t102;
                            gm_l8 = t103;
                        } else {
                            void * t104 = (void *)((uint8_t *)&F.l7);
                            uint8_t t105 = gm_l12;
                            gm_b0_1 t106 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t104, t105);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 277, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t107 = gm_l10;
            uint64_t r108; bool o109 = __builtin_add_overflow(t107, ((uint64_t)1ULL), &r108);
            uint64_t t110 = r108;
            gm_l10 = t110;
        }
    }
gm_lb3:;
    int64_t t111 = gm_l8;
    int64_t t112 = gm_l5;
    int64_t r113; bool o114 = __builtin_add_overflow(t111, t112, &r113);
    if (o114) gm_trap("integer overflow in `+`", gm_srcp2qdr7uqsmui, 284, 5);
    int64_t t115 = r113;
    gm_l8 = t115;
    uint8_t t116 = gm_l6;
    if (t116) {
        void * t117 = gm_l1;
        gm_b0_1 t118 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t117, ((uint8_t)45ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    int64_t t119 = gm_l8;
    uint8_t t120 = (t119 <= ((int64_t)0LL));
    if (t120) {
        void * t121 = gm_l1;
        gm_b16_8 t122;
        GM_ST(void *, (uint8_t *)&t122, (void *)(gm_sjq55q61p743j));
        GM_ST(uintptr_t, (uint8_t *)&t122 + 8, (uintptr_t)(2));
        gm_b0_1 t123 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t121, t122);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l14 = ((uint64_t)0ULL);
        int64_t t124 = gm_l8;
        if (t124 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 288, 22);
        int64_t t125 = (int64_t)((uint64_t)0 - (uint64_t)t124);
        uint64_t t126;
        memset(&t126, 0, sizeof t126); memcpy(&t126, ((uint8_t *)&t125), sizeof t126 < 8 ? sizeof t126 : 8);
        uint64_t t127 = (uint64_t)t126;
        gm_l13 = t127;
        {
            for (;;) {
                uint64_t t128 = gm_l14;
                uint64_t t129 = gm_l13;
                uint8_t t130 = (t128 < t129);
                if (!t130) {
                    goto gm_lb8;
                }
                {
                    {
                        {
                            void * t131 = gm_l1;
                            gm_b0_1 t132 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t131, ((uint8_t)48ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 288, 9);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t133 = gm_l14;
                uint64_t r134; bool o135 = __builtin_add_overflow(t133, ((uint64_t)1ULL), &r134);
                uint64_t t136 = r134;
                gm_l14 = t136;
            }
        }
gm_lb8:;
        void * t137 = gm_l1;
        gm_b16_8 t138 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
        gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)&t138));
        gm_b0_1 t140 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t137, t139);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        int64_t t141 = gm_l8;
        uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
        int64_t t143 = (int64_t)t142;
        uint8_t t144 = (t141 >= t143);
        if (t144) {
            void * t145 = gm_l1;
            gm_b16_8 t146 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
            gm_b16_8 t147 = GM_LD(gm_b16_8, ((uint8_t *)&t146));
            gm_b0_1 t148 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t145, t147);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = ((uint64_t)0ULL);
            int64_t t149 = gm_l8;
            uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
            int64_t t151 = (int64_t)t150;
            int64_t r152; bool o153 = __builtin_sub_overflow(t149, t151, &r152);
            if (o153) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 292, 22);
            int64_t t154 = r152;
            uint64_t t155;
            memset(&t155, 0, sizeof t155); memcpy(&t155, ((uint8_t *)&t154), sizeof t155 < 8 ? sizeof t155 : 8);
            uint64_t t156 = (uint64_t)t155;
            gm_l15 = t156;
            {
                for (;;) {
                    uint64_t t157 = gm_l16;
                    uint64_t t158 = gm_l15;
                    uint8_t t159 = (t157 < t158);
                    if (!t159) {
                        goto gm_lb13;
                    }
                    {
                        {
                            {
                                void * t160 = gm_l1;
                                gm_b0_1 t161 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t160, ((uint8_t)48ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 292, 9);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t162 = gm_l16;
                    uint64_t r163; bool o164 = __builtin_add_overflow(t162, ((uint64_t)1ULL), &r163);
                    uint64_t t165 = r163;
                    gm_l16 = t165;
                }
            }
gm_lb13:;
        } else {
            int64_t t166 = gm_l8;
            uint64_t t167;
            memset(&t167, 0, sizeof t167); memcpy(&t167, ((uint8_t *)&t166), sizeof t167 < 8 ? sizeof t167 : 8);
            uint64_t t168 = (uint64_t)t167;
            gm_l17 = t168;
            void * t169 = gm_l1;
            void * t170 = GM_LD(void *, ((uint8_t *)&F.l7));
            uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
            uint64_t t172 = gm_l17;
            uint64_t t173 = (uintptr_t)((uint64_t)0ULL);
            uint64_t t174 = (uintptr_t)t172;
            if (t173 > t174 || t174 > (uintptr_t)t171) gm_trap_slice(t173, t174, t171, gm_srcp2qdr7uqsmui, 295, 20);
            uint64_t t175 = ((uintptr_t)t172) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t176;
            GM_ST(void *, (uint8_t *)&t176, (void *)(((uint8_t *)t170 + (uintptr_t)((uint64_t)0ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t176 + 8, (uintptr_t)(t175));
            gm_b16_8 t177 = GM_LD(gm_b16_8, ((uint8_t *)&t176));
            gm_b0_1 t178 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t169, t177);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t179 = gm_l1;
            gm_b0_1 t180 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t179, ((uint8_t)46ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t181 = gm_l1;
            void * t182 = GM_LD(void *, ((uint8_t *)&F.l7));
            uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
            uint64_t t184 = gm_l17;
            uint64_t t185 = (uintptr_t)t184;
            uint64_t t186 = (uintptr_t)t183;
            if (t185 > t186 || t186 > (uintptr_t)t183) gm_trap_slice(t185, t186, t183, gm_srcp2qdr7uqsmui, 297, 20);
            uint64_t t187 = ((uintptr_t)t183) - (uintptr_t)t184;
            gm_b16_8 t188;
            GM_ST(void *, (uint8_t *)&t188, (void *)(((uint8_t *)t182 + (uintptr_t)t184 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t188 + 8, (uintptr_t)(t187));
            gm_b16_8 t189 = GM_LD(gm_b16_8, ((uint8_t *)&t188));
            gm_b0_1 t190 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t181, t189);
            if (gm_unw.kind) {
                goto gm_lad;
            }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_write_int_lq1ktof(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1, void * a2) {
    struct gm_fr_write_int_lq1ktof F;
    gm_b16_8 gm_l0; /* b */
    uint8_t gm_l1; /* signed */
    void * gm_l2; /* out */
    unsigned __int128 gm_l3; /* v */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    uint8_t gm_l7; /* c */
    uint64_t gm_l9; /* n */
    GM_STACK_CHECK(&F, 690u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l10;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_b16_8 t17 = gm_l0;
    gm_l4 = t17;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l5;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                uint64_t t21 = gm_l5;
                void * t22 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t24 = gm_l5;
                uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)t22) + (uintptr_t)t24 * 1));
                gm_tf5srh4mp4b3i t26;
                GM_ST(uint8_t, (uint8_t *)&t26 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t26 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t26 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t26 + 0), t21);
                GM_ST(uint8_t, ((uint8_t *)&t26 + 8), t25);
                gm_l10 = t26;
                {
                    {
                        uint64_t t27 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                        gm_l6 = t27;
                        uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 8));
                        gm_l7 = t28;
                        unsigned __int128 t29 = gm_l3;
                        uint8_t t30 = gm_l7;
                        unsigned __int128 t31 = (unsigned __int128)t30;
                        uint64_t t32 = gm_l6;
                        uint64_t r33; bool o34 = __builtin_mul_overflow(t32, ((uint64_t)8ULL), &r33);
                        if (o34) gm_trap("integer overflow in `*`", gm_srcp2qdr7uqsmui, 314, 53);
                        uint64_t t35 = r33;
                        unsigned __int128 t36 = (unsigned __int128)t35;
                        unsigned __int128 n37 = (unsigned __int128)t36;
                        if (n37 >= 128) gm_trap_shift((uint64_t)n37, "u128", gm_srcp2qdr7uqsmui, 314, 37);
                        unsigned __int128 r38 = (unsigned __int128)((unsigned __int128)t31 << (int)n37);
                        bool o39 = (unsigned __int128)(r38 >> (int)n37) != t31;
                        if (o39) gm_trap("integer overflow in `<<`", gm_srcp2qdr7uqsmui, 314, 37);
                        unsigned __int128 t40 = r38;
                        unsigned __int128 t41 = (unsigned __int128)(t29 | t40);
                        gm_l3 = t41;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 314, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t42 = gm_l5;
            uint64_t r43; bool o44 = __builtin_add_overflow(t42, ((uint64_t)1ULL), &r43);
            uint64_t t45 = r43;
            gm_l5 = t45;
        }
    }
gm_lb1:;
    {
        {
            uint8_t t46 = gm_l1;
            if (!t46) {
                goto gm_lb7;
            }
            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t48 = (t47 > ((uint64_t)0ULL));
            if (!t48) {
                goto gm_lb7;
            }
            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t50 = (t49 < ((uint64_t)16ULL));
            if (!t50) {
                goto gm_lb7;
            }
            void * t51 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t r54; bool o55 = __builtin_sub_overflow(t53, ((uint64_t)1ULL), &r54);
            if (o55) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 315, 50);
            uint64_t t56 = r54;
            if ((uintptr_t)t56 >= (uintptr_t)(t52)) gm_trap_index((uintptr_t)t56, t52, gm_srcp2qdr7uqsmui, 315, 48);
            uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)t51) + (uintptr_t)t56 * 1));
            uint8_t t58 = (t57 >= ((uint8_t)128ULL));
            if (!t58) {
                goto gm_lb7;
            }
            unsigned __int128 t59 = gm_l3;
            unsigned __int128 t60 = (unsigned __int128)~((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
            uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t r62; bool o63 = __builtin_mul_overflow(t61, ((uint64_t)8ULL), &r62);
            if (o63) gm_trap("integer overflow in `*`", gm_srcp2qdr7uqsmui, 317, 31);
            uint64_t t64 = r62;
            unsigned __int128 t65 = (unsigned __int128)t64;
            unsigned __int128 n66 = (unsigned __int128)t65;
            if (n66 >= 128) gm_trap_shift((uint64_t)n66, "u128", gm_srcp2qdr7uqsmui, 317, 14);
            unsigned __int128 r67 = (unsigned __int128)((unsigned __int128)t60 << (int)n66);
            bool o68 = (unsigned __int128)(r67 >> (int)n66) != t60;
            if (o68) gm_trap("integer overflow in `<<`", gm_srcp2qdr7uqsmui, 317, 14);
            unsigned __int128 t69 = r67;
            unsigned __int128 t70 = (unsigned __int128)(t59 | t69);
            gm_l3 = t70;
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    {
        {
            uint8_t t71 = gm_l1;
            if (!t71) {
                goto gm_lb9;
            }
            unsigned __int128 t72 = gm_l3;
            unsigned __int128 n73 = (unsigned __int128)((uint64_t)127ULL);
            if (n73 >= 128) gm_trap_shift((uint64_t)n73, "u128", gm_srcp2qdr7uqsmui, 319, 19);
            unsigned __int128 t74 = (unsigned __int128)(t72 >> (int)n73);
            uint8_t t75 = ((t74 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))));
            if (!t75) {
                goto gm_lb9;
            }
            void * t76 = gm_l2;
            gm_b0_1 t77 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t76, ((uint8_t)45ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            unsigned __int128 t78 = gm_l3;
            unsigned __int128 t79 = (unsigned __int128)~t78;
            unsigned __int128 r80; bool o81 = __builtin_add_overflow(t79, ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)), &r80);
            unsigned __int128 t82 = r80;
            gm_l3 = t82;
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb10;
            }
            {
                uint64_t t83 = gm_l9;
                if ((uintptr_t)t83 >= (uintptr_t)(((uint64_t)40ULL))) gm_trap_index((uintptr_t)t83, ((uint64_t)40ULL), gm_srcp2qdr7uqsmui, 326, 9);
                unsigned __int128 t84 = gm_l3;
                if (((unsigned __int128)(((unsigned __int128)0ULL << 64) | 10ULL)) == 0) gm_trap("division by zero", gm_srcp2qdr7uqsmui, 326, 28);
                unsigned __int128 t85 = (unsigned __int128)(t84 % ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 10ULL)));
                if (!((unsigned __int128)(t85) <= (((unsigned __int128)0ULL << 64) | 255ULL))) gm_trap("integer conversion out of range", gm_srcp2qdr7uqsmui, 326, 27);
                uint8_t t86 = (uint8_t)t85;
                uint8_t r87; bool o88 = __builtin_add_overflow(((uint8_t)48ULL), t86, &r87);
                if (o88) gm_trap("integer overflow in `+`", gm_srcp2qdr7uqsmui, 326, 21);
                uint8_t t89 = r87;
                GM_ST(uint8_t, (((uint8_t *)&F.l8) + (uintptr_t)t83 * 1), t89);
                uint64_t t90 = gm_l9;
                uint64_t r91; bool o92 = __builtin_add_overflow(t90, ((uint64_t)1ULL), &r91);
                if (o92) gm_trap("integer overflow in `+`", gm_srcp2qdr7uqsmui, 327, 9);
                uint64_t t93 = r91;
                gm_l9 = t93;
                unsigned __int128 t94 = gm_l3;
                if (((unsigned __int128)(((unsigned __int128)0ULL << 64) | 10ULL)) == 0) gm_trap("division by zero", gm_srcp2qdr7uqsmui, 328, 9);
                unsigned __int128 t95 = (unsigned __int128)(t94 / ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 10ULL)));
                gm_l3 = t95;
                unsigned __int128 t96 = gm_l3;
                uint8_t t97 = ((t96 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL))));
                if (t97) {
                    goto gm_lb10;
                }
            }
gm_lb12:;
        }
    }
gm_lb10:;
    {
        for (;;) {
            uint64_t t98 = gm_l9;
            uint8_t t99 = (t98 > ((uint64_t)0ULL));
            if (!t99) {
                goto gm_lb13;
            }
            {
                uint64_t t100 = gm_l9;
                uint64_t r101; bool o102 = __builtin_sub_overflow(t100, ((uint64_t)1ULL), &r101);
                if (o102) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 332, 9);
                uint64_t t103 = r101;
                gm_l9 = t103;
                void * t104 = gm_l2;
                uint64_t t105 = gm_l9;
                if ((uintptr_t)t105 >= (uintptr_t)(((uint64_t)40ULL))) gm_trap_index((uintptr_t)t105, ((uint64_t)40ULL), gm_srcp2qdr7uqsmui, 333, 18);
                uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + (uintptr_t)t105 * 1));
                gm_b0_1 t107 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t104, t106);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb15:;
        }
    }
gm_lb13:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
