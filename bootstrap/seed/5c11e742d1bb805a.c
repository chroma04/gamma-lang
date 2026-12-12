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
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; uint32_t v1; } f1; } gm_tj2m9dbh1ekv6;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t f2; uint8_t p3[6]; gm_b16_8 f3; void * f4; void * f5; gm_tl874t2atnlh3 f6; uint8_t pe[4]; } gm_t24301fas1b2a;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { void * f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t63o49kghhc9t;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t f2; uint8_t p3[6]; void * f3; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tf2orqcrphmek;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
_Static_assert(sizeof(gm_tj2m9dbh1ekv6) == 8 && _Alignof(gm_tj2m9dbh1ekv6) == 4 && offsetof(gm_tj2m9dbh1ekv6, f0) == 0 && offsetof(gm_tj2m9dbh1ekv6, f1) == 4, "layout of `IntSuffix`");
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
typedef struct { gm_b16_8 f0; void * f1; void * f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_tndsf0a4f4lj0;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; gm_t9qkh0rsooc8d f3; uint8_t p4[7]; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tv2uf4leil5hq;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
_Static_assert(sizeof(gm_t24301fas1b2a) == 72 && _Alignof(gm_t24301fas1b2a) == 8 && offsetof(gm_t24301fas1b2a, f0) == 0 && offsetof(gm_t24301fas1b2a, f1) == 16 && offsetof(gm_t24301fas1b2a, f2) == 17 && offsetof(gm_t24301fas1b2a, f3) == 24 && offsetof(gm_t24301fas1b2a, f4) == 40 && offsetof(gm_t24301fas1b2a, f5) == 48 && offsetof(gm_t24301fas1b2a, f6) == 56, "layout of `FieldDecl`");
_Static_assert(sizeof(gm_t63o49kghhc9t) == 24 && _Alignof(gm_t63o49kghhc9t) == 8 && offsetof(gm_t63o49kghhc9t, f0) == 0 && offsetof(gm_t63o49kghhc9t, f1) == 8, "layout of `Spread`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
typedef struct { void * f0; gm_b16_8 f1; gm_th2lqbo77pvsc f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_t7bjbmukv26e7;
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
typedef struct { gm_t08olq97rscn3 f0; gm_b16_8 f1; void * f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_t99vmhfllumbh;
typedef struct { void * f0; gm_th2lqbo77pvsc f1; } gm_tagc77imt2chm;
typedef struct { gm_b16_8 f0; gm_tv2uf4leil5hq f1; } gm_taiafe1jasg4m;
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
typedef struct { gm_tibupt4dmcqai f0; gm_tl874t2atnlh3 f1; uint8_t p2[4]; gm_t79rbdv4rafe5 f2; uint8_t f3; uint8_t pe[7]; } gm_tcfiotghd1s5k;
typedef struct { gm_t08olq97rscn3 f0; gm_t79rbdv4rafe5 f1; } gm_tcuumjkg5eni6;
typedef struct { gm_t08olq97rscn3 f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; gm_b16_8 f2; void * f3; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tema2sg9jt2g9;
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_tf2orqcrphmek) == 56 && _Alignof(gm_tf2orqcrphmek) == 8 && offsetof(gm_tf2orqcrphmek, f0) == 0 && offsetof(gm_tf2orqcrphmek, f1) == 16 && offsetof(gm_tf2orqcrphmek, f2) == 17 && offsetof(gm_tf2orqcrphmek, f3) == 24 && offsetof(gm_tf2orqcrphmek, f4) == 32 && offsetof(gm_tf2orqcrphmek, f5) == 40, "layout of `Param`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
typedef struct { uint8_t f0; union { gm_ts6oqppjh0ba3 v0; } f1; } gm_tjsp7bhdn2e8j;
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tkacitepg5fk0;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; void * f2; gm_th2lqbo77pvsc f3; gm_tl874t2atnlh3 f4; uint8_t pe[4]; } gm_tlivgedjs5ps3;
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
_Static_assert(sizeof(gm_tndsf0a4f4lj0) == 48 && _Alignof(gm_tndsf0a4f4lj0) == 8 && offsetof(gm_tndsf0a4f4lj0, f0) == 0 && offsetof(gm_tndsf0a4f4lj0, f1) == 16 && offsetof(gm_tndsf0a4f4lj0, f2) == 24 && offsetof(gm_tndsf0a4f4lj0, f3) == 32, "layout of `Arm`");
typedef struct { gm_t08olq97rscn3 f0; void * f1; void * f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_tnljbma3s3h16;
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { gm_t08olq97rscn3 f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tpv68m88f9lcr;
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_t08olq97rscn3 f0; void * f1; } gm_ts686ckv8ehm2;
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
_Static_assert(sizeof(gm_tv2uf4leil5hq) == 64 && _Alignof(gm_tv2uf4leil5hq) == 8 && offsetof(gm_tv2uf4leil5hq, f0) == 0 && offsetof(gm_tv2uf4leil5hq, f1) == 8 && offsetof(gm_tv2uf4leil5hq, f2) == 24 && offsetof(gm_tv2uf4leil5hq, f3) == 32 && offsetof(gm_tv2uf4leil5hq, f4) == 40 && offsetof(gm_tv2uf4leil5hq, f5) == 48, "layout of `Binding`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_th2lqbo77pvsc v1; } f1; } gm_tvul7d1mdc2eq;
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
typedef struct { gm_t1s75i08qtptd f0; gm_t08olq97rscn3 f1; gm_t79rbdv4rafe5 f2; } gm_t43d6nbdfap6p;
typedef struct { gm_b16_8 f0; gm_tjsp7bhdn2e8j f1; uint8_t p2[5]; void * f2; } gm_t4d1qrgh0vnq1;
typedef struct { gm_tvul7d1mdc2eq f0; uint8_t f1; uint8_t pe[7]; } gm_t4eh5qkgoio6s;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; void * v1; gm_tlcl4u558l6p5 v2; void * v3; void * v4; void * v5; gm_tagc77imt2chm v6; gm_b16_8 v7; } f1; } gm_t672h5ilhuiqu;
typedef struct { gm_t08olq97rscn3 f0; gm_tlivgedjs5ps3 f1; } gm_t70h2c775g4n7;
_Static_assert(sizeof(gm_t7bjbmukv26e7) == 64 && _Alignof(gm_t7bjbmukv26e7) == 8 && offsetof(gm_t7bjbmukv26e7, f0) == 0 && offsetof(gm_t7bjbmukv26e7, f1) == 8 && offsetof(gm_t7bjbmukv26e7, f2) == 24 && offsetof(gm_t7bjbmukv26e7, f3) == 48, "layout of `WhenItems`");
_Static_assert(sizeof(gm_t99vmhfllumbh) == 72 && _Alignof(gm_t99vmhfllumbh) == 8 && offsetof(gm_t99vmhfllumbh, f0) == 0 && offsetof(gm_t99vmhfllumbh, f1) == 32 && offsetof(gm_t99vmhfllumbh, f2) == 48 && offsetof(gm_t99vmhfllumbh, f3) == 56, "layout of `Clause`");
_Static_assert(sizeof(gm_tagc77imt2chm) == 32 && _Alignof(gm_tagc77imt2chm) == 8 && offsetof(gm_tagc77imt2chm, f0) == 0 && offsetof(gm_tagc77imt2chm, f1) == 8, "layout of `PathPattern`");
_Static_assert(sizeof(gm_taiafe1jasg4m) == 80 && _Alignof(gm_taiafe1jasg4m) == 8 && offsetof(gm_taiafe1jasg4m, f0) == 0 && offsetof(gm_taiafe1jasg4m, f1) == 16, "layout of `(attrs: []Attribute, binding: Binding)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
_Static_assert(sizeof(gm_tcfiotghd1s5k) == 88 && _Alignof(gm_tcfiotghd1s5k) == 8 && offsetof(gm_tcfiotghd1s5k, f0) == 0 && offsetof(gm_tcfiotghd1s5k, f1) == 24 && offsetof(gm_tcfiotghd1s5k, f2) == 40 && offsetof(gm_tcfiotghd1s5k, f3) == 80, "layout of `TestDecl`");
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
_Static_assert(sizeof(gm_tcuumjkg5eni6) == 72 && _Alignof(gm_tcuumjkg5eni6) == 8 && offsetof(gm_tcuumjkg5eni6, f0) == 0 && offsetof(gm_tcuumjkg5eni6, f1) == 32, "layout of `IfBranch`");
_Static_assert(sizeof(gm_tema2sg9jt2g9) == 88 && _Alignof(gm_tema2sg9jt2g9) == 8 && offsetof(gm_tema2sg9jt2g9, f0) == 0 && offsetof(gm_tema2sg9jt2g9, f1) == 32 && offsetof(gm_tema2sg9jt2g9, f2) == 40 && offsetof(gm_tema2sg9jt2g9, f3) == 56 && offsetof(gm_tema2sg9jt2g9, f4) == 64 && offsetof(gm_tema2sg9jt2g9, f5) == 72, "layout of `OpDecl`");
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t24301fas1b2a v0; gm_t7bjbmukv26e7 v1; } f1; } gm_tfc3oljlofib6;
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
_Static_assert(sizeof(gm_tjsp7bhdn2e8j) == 3 && _Alignof(gm_tjsp7bhdn2e8j) == 1 && offsetof(gm_tjsp7bhdn2e8j, f0) == 0 && offsetof(gm_tjsp7bhdn2e8j, f1) == 1, "layout of `AssignOp`");
_Static_assert(sizeof(gm_tkacitepg5fk0) == 72 && _Alignof(gm_tkacitepg5fk0) == 8 && offsetof(gm_tkacitepg5fk0, f0) == 0 && offsetof(gm_tkacitepg5fk0, f1) == 32 && offsetof(gm_tkacitepg5fk0, f2) == 56, "layout of `Attribute`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tv2uf4leil5hq v0; gm_t7bjbmukv26e7 v1; void * v2; gm_tcfiotghd1s5k v3; void * v4; } f1; } gm_tkoope2qgegd9;
_Static_assert(sizeof(gm_tlivgedjs5ps3) == 72 && _Alignof(gm_tlivgedjs5ps3) == 8 && offsetof(gm_tlivgedjs5ps3, f0) == 0 && offsetof(gm_tlivgedjs5ps3, f1) == 16 && offsetof(gm_tlivgedjs5ps3, f2) == 24 && offsetof(gm_tlivgedjs5ps3, f3) == 32 && offsetof(gm_tlivgedjs5ps3, f4) == 56, "layout of `FnSig`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tnljbma3s3h16 v0; gm_t7bjbmukv26e7 v1; gm_t63o49kghhc9t v2; } f1; } gm_tnc9an6m64suj;
typedef struct { gm_tbci5ospk5nnn f0; gm_tbci5ospk5nnn f1; } gm_tngtuiuskn938;
_Static_assert(sizeof(gm_tnljbma3s3h16) == 64 && _Alignof(gm_tnljbma3s3h16) == 8 && offsetof(gm_tnljbma3s3h16, f0) == 0 && offsetof(gm_tnljbma3s3h16, f1) == 32 && offsetof(gm_tnljbma3s3h16, f2) == 40 && offsetof(gm_tnljbma3s3h16, f3) == 48, "layout of `Variant`");
typedef struct { uint64_t f0; gm_tvul7d1mdc2eq f1; } gm_toho9hmgj287v;
_Static_assert(sizeof(gm_tpv68m88f9lcr) == 56 && _Alignof(gm_tpv68m88f9lcr) == 8 && offsetof(gm_tpv68m88f9lcr, f0) == 0 && offsetof(gm_tpv68m88f9lcr, f1) == 32 && offsetof(gm_tpv68m88f9lcr, f2) == 40, "layout of `Constraint`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_ts686ckv8ehm2) == 40 && _Alignof(gm_ts686ckv8ehm2) == 8 && offsetof(gm_ts686ckv8ehm2, f0) == 0 && offsetof(gm_ts686ckv8ehm2, f1) == 32, "layout of `(name: Ident, ty: ^Expr)`");
_Static_assert(sizeof(gm_tvul7d1mdc2eq) == 32 && _Alignof(gm_tvul7d1mdc2eq) == 8 && offsetof(gm_tvul7d1mdc2eq, f0) == 0 && offsetof(gm_tvul7d1mdc2eq, f1) == 8, "layout of `Pick`");
_Static_assert(sizeof(gm_t43d6nbdfap6p) == 112 && _Alignof(gm_t43d6nbdfap6p) == 8 && offsetof(gm_t43d6nbdfap6p, f0) == 0 && offsetof(gm_t43d6nbdfap6p, f1) == 40 && offsetof(gm_t43d6nbdfap6p, f2) == 72, "layout of `WhileStmt`");
_Static_assert(sizeof(gm_t4d1qrgh0vnq1) == 32 && _Alignof(gm_t4d1qrgh0vnq1) == 8 && offsetof(gm_t4d1qrgh0vnq1, f0) == 0 && offsetof(gm_t4d1qrgh0vnq1, f1) == 16 && offsetof(gm_t4d1qrgh0vnq1, f2) == 24, "layout of `(places: []Expr, op: AssignOp, value: ^Expr)`");
_Static_assert(sizeof(gm_t4eh5qkgoio6s) == 40 && _Alignof(gm_t4eh5qkgoio6s) == 8 && offsetof(gm_t4eh5qkgoio6s, f0) == 0 && offsetof(gm_t4eh5qkgoio6s, f1) == 32, "layout of `?Sx`");
_Static_assert(sizeof(gm_t672h5ilhuiqu) == 40 && _Alignof(gm_t672h5ilhuiqu) == 8 && offsetof(gm_t672h5ilhuiqu, f0) == 0 && offsetof(gm_t672h5ilhuiqu, f1) == 8, "layout of `PatternKind`");
_Static_assert(sizeof(gm_t70h2c775g4n7) == 104 && _Alignof(gm_t70h2c775g4n7) == 8 && offsetof(gm_t70h2c775g4n7, f0) == 0 && offsetof(gm_t70h2c775g4n7, f1) == 32, "layout of `(name: Ident, sig: FnSig)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_t672h5ilhuiqu f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tchftectkig9o;
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tfc3oljlofib6) == 80 && _Alignof(gm_tfc3oljlofib6) == 8 && offsetof(gm_tfc3oljlofib6, f0) == 0 && offsetof(gm_tfc3oljlofib6, f1) == 8, "layout of `StructMember`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t70h2c775g4n7 v0; gm_ts686ckv8ehm2 v1; } f1; } gm_tg69e9d4krfe7;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tjmgfr376jbv2 v11; void * v12; gm_t3mf58gv9kf3n v13; void * v14; gm_tlljg61a2ctgq v15; gm_t3mf58gv9kf3n v16; gm_tao63pk3r18v5 v17; gm_tioie2ju3q4ul v18; gm_tupk62cr6lbdu v19; void * v20; gm_tgtub0v94d5u5 v21; gm_tgtub0v94d5u5 v22; gm_tgtub0v94d5u5 v23; gm_t3mf58gv9kf3n v24; gm_t3mf58gv9kf3n v25; void * v26; void * v27; void * v28; void * v29; void * v30; gm_tpe1hv3fekn05 v31; void * v32; void * v33; gm_tibupt4dmcqai v34; void * v35; void * v36; void * v37; void * v38; void * v39; gm_t79rbdv4rafe5 v40; void * v41; gm_tchr52g0ema53 v42; gm_t1s75i08qtptd v43; gm_t3mf58gv9kf3n v44; gm_tet9guhev5r4u v45; } f1; } gm_tgred596vnmpr;
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_tkoope2qgegd9) == 96 && _Alignof(gm_tkoope2qgegd9) == 8 && offsetof(gm_tkoope2qgegd9, f0) == 0 && offsetof(gm_tkoope2qgegd9, f1) == 8, "layout of `ItemKind`");
_Static_assert(sizeof(gm_tnc9an6m64suj) == 72 && _Alignof(gm_tnc9an6m64suj) == 8 && offsetof(gm_tnc9an6m64suj, f0) == 0 && offsetof(gm_tnc9an6m64suj, f1) == 8, "layout of `UnionMember`");
_Static_assert(sizeof(gm_tngtuiuskn938) == 96 && _Alignof(gm_tngtuiuskn938) == 8 && offsetof(gm_tngtuiuskn938, f0) == 0 && offsetof(gm_tngtuiuskn938, f1) == 48, "layout of `Rat`");
_Static_assert(sizeof(gm_toho9hmgj287v) == 40 && _Alignof(gm_toho9hmgj287v) == 8 && offsetof(gm_toho9hmgj287v, f0) == 0 && offsetof(gm_toho9hmgj287v, f1) == 8, "layout of `(usize, Sx)`");
typedef struct { uint32_t f0; gm_tl874t2atnlh3 f1; gm_th2lqbo77pvsc f2; gm_b16_8 f3; gm_t9qkh0rsooc8d f4; uint8_t p5[7]; gm_tkoope2qgegd9 f5; } gm_tvpnktv5fo8nl;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tgred596vnmpr f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t5si4verbkncp;
typedef struct { gm_b16_8 f0; gm_tg69e9d4krfe7 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t7rh4gj19r55v;
typedef struct { gm_t1s75i08qtptd f0; gm_tchftectkig9o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tadebv0hfcfqk;
_Static_assert(sizeof(gm_tchftectkig9o) == 64 && _Alignof(gm_tchftectkig9o) == 8 && offsetof(gm_tchftectkig9o, f0) == 0 && offsetof(gm_tchftectkig9o, f1) == 8 && offsetof(gm_tchftectkig9o, f2) == 48, "layout of `Pattern`");
typedef struct { gm_tchftectkig9o f0; void * f1; } gm_tcjm0mtpapvvu;
typedef struct { gm_tchftectkig9o f0; void * f1; void * f2; } gm_te9h6095edflt;
_Static_assert(sizeof(gm_tg69e9d4krfe7) == 112 && _Alignof(gm_tg69e9d4krfe7) == 8 && offsetof(gm_tg69e9d4krfe7, f0) == 0 && offsetof(gm_tg69e9d4krfe7, f1) == 8, "layout of `ForeignMemberKind`");
_Static_assert(sizeof(gm_tgred596vnmpr) == 72 && _Alignof(gm_tgred596vnmpr) == 8 && offsetof(gm_tgred596vnmpr, f0) == 0 && offsetof(gm_tgred596vnmpr, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_tvpnktv5fo8nl) == 160 && _Alignof(gm_tvpnktv5fo8nl) == 8 && offsetof(gm_tvpnktv5fo8nl, f0) == 0 && offsetof(gm_tvpnktv5fo8nl, f1) == 4 && offsetof(gm_tvpnktv5fo8nl, f2) == 16 && offsetof(gm_tvpnktv5fo8nl, f3) == 40 && offsetof(gm_tvpnktv5fo8nl, f4) == 56 && offsetof(gm_tvpnktv5fo8nl, f5) == 64, "layout of `Item`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_taiafe1jasg4m v0; gm_t4d1qrgh0vnq1 v1; void * v2; gm_tgtub0v94d5u5 v3; void * v4; gm_t43d6nbdfap6p v5; gm_te9h6095edflt v6; gm_t79rbdv4rafe5 v7; } f1; } gm_t47bjljfsjgq0;
_Static_assert(sizeof(gm_t5si4verbkncp) == 96 && _Alignof(gm_t5si4verbkncp) == 8 && offsetof(gm_t5si4verbkncp, f0) == 0 && offsetof(gm_t5si4verbkncp, f1) == 8 && offsetof(gm_t5si4verbkncp, f2) == 80, "layout of `Expr`");
typedef struct { gm_t1s75i08qtptd f0; gm_t5si4verbkncp f1; uint8_t f2; uint8_t pe[7]; } gm_t73fjcitlc1g0;
_Static_assert(sizeof(gm_t7rh4gj19r55v) == 144 && _Alignof(gm_t7rh4gj19r55v) == 8 && offsetof(gm_t7rh4gj19r55v, f0) == 0 && offsetof(gm_t7rh4gj19r55v, f1) == 16 && offsetof(gm_t7rh4gj19r55v, f2) == 128, "layout of `ForeignMember`");
typedef struct { uint64_t f0; gm_t5si4verbkncp f1; } gm_ta74l48cll4ro;
_Static_assert(sizeof(gm_tadebv0hfcfqk) == 120 && _Alignof(gm_tadebv0hfcfqk) == 8 && offsetof(gm_tadebv0hfcfqk, f0) == 0 && offsetof(gm_tadebv0hfcfqk, f1) == 40 && offsetof(gm_tadebv0hfcfqk, f2) == 104, "layout of `PatArg`");
_Static_assert(sizeof(gm_tcjm0mtpapvvu) == 72 && _Alignof(gm_tcjm0mtpapvvu) == 8 && offsetof(gm_tcjm0mtpapvvu, f0) == 0 && offsetof(gm_tcjm0mtpapvvu, f1) == 64, "layout of `(pat: Pattern, value: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcjm0mtpapvvu v0; void * v1; } f1; } gm_tdbtfpmsagqs6;
_Static_assert(sizeof(gm_te9h6095edflt) == 80 && _Alignof(gm_te9h6095edflt) == 8 && offsetof(gm_te9h6095edflt, f0) == 0 && offsetof(gm_te9h6095edflt, f1) == 64 && offsetof(gm_te9h6095edflt, f2) == 72, "layout of `(pat: Pattern, value: ^Expr, fallback: ^Expr)`");
typedef struct { gm_t08olq97rscn3 f0; gm_t5si4verbkncp f1; } gm_tjtk8h3nu7tan;
_Static_assert(sizeof(gm_t47bjljfsjgq0) == 120 && _Alignof(gm_t47bjljfsjgq0) == 8 && offsetof(gm_t47bjljfsjgq0, f0) == 0 && offsetof(gm_t47bjljfsjgq0, f1) == 8, "layout of `StmtKind`");
_Static_assert(sizeof(gm_t73fjcitlc1g0) == 144 && _Alignof(gm_t73fjcitlc1g0) == 8 && offsetof(gm_t73fjcitlc1g0, f0) == 0 && offsetof(gm_t73fjcitlc1g0, f1) == 40 && offsetof(gm_t73fjcitlc1g0, f2) == 136, "layout of `TupleElem`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t5si4verbkncp v0; gm_tjtk8h3nu7tan v1; gm_t5si4verbkncp v2; } f1; } gm_t7gks08e82ne4;
_Static_assert(sizeof(gm_ta74l48cll4ro) == 104 && _Alignof(gm_ta74l48cll4ro) == 8 && offsetof(gm_ta74l48cll4ro, f0) == 0 && offsetof(gm_ta74l48cll4ro, f1) == 8, "layout of `(usize, Expr)`");
_Static_assert(sizeof(gm_tdbtfpmsagqs6) == 80 && _Alignof(gm_tdbtfpmsagqs6) == 8 && offsetof(gm_tdbtfpmsagqs6, f0) == 0 && offsetof(gm_tdbtfpmsagqs6, f1) == 8, "layout of `CondPart`");
_Static_assert(sizeof(gm_tjtk8h3nu7tan) == 128 && _Alignof(gm_tjtk8h3nu7tan) == 8 && offsetof(gm_tjtk8h3nu7tan, f0) == 0 && offsetof(gm_tjtk8h3nu7tan, f1) == 32, "layout of `(name: Ident, value: Expr)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_t47bjljfsjgq0 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tvci7avqdv94q;
_Static_assert(sizeof(gm_t7gks08e82ne4) == 136 && _Alignof(gm_t7gks08e82ne4) == 8 && offsetof(gm_t7gks08e82ne4, f0) == 0 && offsetof(gm_t7gks08e82ne4, f1) == 8, "layout of `ArgKind`");
typedef struct { gm_t7gks08e82ne4 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tghiimnea794m;
_Static_assert(sizeof(gm_tvci7avqdv94q) == 144 && _Alignof(gm_tvci7avqdv94q) == 8 && offsetof(gm_tvci7avqdv94q, f0) == 0 && offsetof(gm_tvci7avqdv94q, f1) == 8 && offsetof(gm_tvci7avqdv94q, f2) == 128, "layout of `Stmt`");
_Static_assert(sizeof(gm_tghiimnea794m) == 152 && _Alignof(gm_tghiimnea794m) == 8 && offsetof(gm_tghiimnea794m, f0) == 0 && offsetof(gm_tghiimnea794m, f1) == 136, "layout of `Arg`");
struct gm_fr_assign_op_name_8crhefq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_atom_of_bytes_dj32elq {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_binop_name_1d6k17q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_bnode_hu9fd4q {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* rest */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_const_type_o8v21gi {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* v */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_arg_9iv8pdv {
    gm_frame h;
    gm_t5si4verbkncp l1; /* e */
    gm_t5si4verbkncp l3; /* e */
    gm_t5si4verbkncp l4; /* e */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_arm_8jsad7u {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* pats */
    gm_tchftectkig9o l4; /* p */
    gm_trqfvmjtt4sij l5; /* v */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_attr_qdd7k06 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_trqfvmjtt4sij l3; /* xs */
    gm_t5si4verbkncp l6; /* e */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_binding_b27qkdk {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_trqfvmjtt4sij l2; /* ns */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_block_5utjqg0 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tvci7avqdv94q l4; /* s */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_clause_kje51q9 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* params */
    gm_trqfvmjtt4sij l5; /* v */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_cond_cu0s815 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tdbtfpmsagqs6 l4; /* part */
    gm_tchftectkig9o l5; /* pat */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_constraints_68aa75n {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tpv68m88f9lcr l4; /* c */
    gm_t4eh5qkgoio6s ret;
};
struct gm_fr_dump_effect_lit_4vqnm1n {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tema2sg9jt2g9 l5; /* op */
    gm_trqfvmjtt4sij l7; /* ov */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_effects_4fqcm0g {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_t5si4verbkncp l4; /* e */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_expr_l3bbdps {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_trqfvmjtt4sij l7; /* text */
    gm_t73fjcitlc1g0 l18; /* t */
    gm_tjmgfr376jbv2 l24; /* x */
    gm_tghiimnea794m l35; /* a */
    gm_t99vmhfllumbh l68; /* c */
    gm_t7rh4gj19r55v l73; /* m */
    gm_tndsf0a4f4lj0 l78; /* a */
    gm_trqfvmjtt4sij l81; /* hs */
    gm_t5si4verbkncp l85; /* h */
    gm_trqfvmjtt4sij l87; /* es */
    gm_t5si4verbkncp l90; /* x */
    gm_trqfvmjtt4sij l94; /* ps */
    gm_tchftectkig9o l97; /* p */
    gm_t79rbdv4rafe5 l98; /* b */
    gm_tchr52g0ema53 l100; /* b */
    gm_tet9guhev5r4u l106; /* i */
    gm_trqfvmjtt4sij l108; /* items */
    gm_tghiimnea794m l111; /* a */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_file_cno3fos {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* items */
    gm_tvpnktv5fo8nl l5; /* item */
    gm_b0_1 ret;
};
struct gm_fr_dump_fn_lit_tchlprc {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* tail */
    gm_t79rbdv4rafe5 l3; /* b */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_fn_sig_4ip3qer {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* tail */
    gm_trqfvmjtt4sij l3; /* v */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_foreign_member_vrht12f {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tlivgedjs5ps3 l3; /* sig */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_handler_decl_htmrmsf {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_t99vmhfllumbh l6; /* c */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_if_3qo5nul {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tcuumjkg5eni6 l4; /* b */
    gm_trqfvmjtt4sij l5; /* bv */
    gm_t79rbdv4rafe5 l6; /* b */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_item_bs3lq5m {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tv2uf4leil5hq l4; /* b */
    gm_t7bjbmukv26e7 l5; /* w */
    gm_tcfiotghd1s5k l7; /* t */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_items_atcioo9 {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* v */
    gm_tvpnktv5fo8nl l5; /* item */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_param_kr39os0 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* ns */
    gm_trqfvmjtt4sij l5; /* v */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_params_vfgaabj {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tf2orqcrphmek l4; /* p */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_pat_arg_ai8l7kq {
    gm_frame h;
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_pattern_q6u5c24 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_trqfvmjtt4sij l12; /* items */
    gm_tadebv0hfcfqk l15; /* a */
    gm_tadebv0hfcfqk l19; /* a */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_stmt_tfqg5dm {
    gm_frame h;
    gm_tv2uf4leil5hq l2; /* binding */
    gm_trqfvmjtt4sij l3; /* v */
    gm_trqfvmjtt4sij l7; /* ps */
    gm_t5si4verbkncp l10; /* p */
    gm_trqfvmjtt4sij l11; /* v */
    gm_t43d6nbdfap6p l16; /* w */
    gm_trqfvmjtt4sij l17; /* v */
    gm_tchftectkig9o l19; /* pat */
    gm_trqfvmjtt4sij l22; /* v */
    gm_t79rbdv4rafe5 l23; /* b */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_struct_lit_n9dqlnm {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tfc3oljlofib6 l6; /* m */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_struct_member_q034tdn {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_t24301fas1b2a l2; /* f */
    gm_trqfvmjtt4sij l4; /* ns */
    gm_t7bjbmukv26e7 l9; /* w */
    gm_trqfvmjtt4sij l10; /* th */
    gm_tfc3oljlofib6 l13; /* x */
    gm_trqfvmjtt4sij l15; /* el */
    gm_tfc3oljlofib6 l18; /* x */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_tuple_elem_bul8rgi {
    gm_frame h;
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_union_lit_leu6qp2 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tnc9an6m64suj l7; /* m */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_union_member_4lopa45 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tnljbma3s3h16 l2; /* var */
    gm_t7bjbmukv26e7 l6; /* w */
    gm_trqfvmjtt4sij l7; /* th */
    gm_tnc9an6m64suj l10; /* x */
    gm_trqfvmjtt4sij l12; /* el */
    gm_tnc9an6m64suj l15; /* x */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_when_items_16tgm3i {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_when_stmt_hdq14ev {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_t79rbdv4rafe5 l2; /* b */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_empty_slice_bjhhdfn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_i72a9oi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fits_mco2o3v {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_flat_hstd39j {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_float_suffix_7g3bh9c {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_32n178h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_c0h6o29 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ii9pvls {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_s4n90cc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_ident_sx_kd0v352 {
    gm_frame h;
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_is_integer_ab2ohk2 {
    gm_frame h;
    gm_tngtuiuskn938 l0; /* r */
    uint8_t ret;
};
struct gm_fr_list_ccsq5cl {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_make_list_cicccjr {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* rest */
    gm_trqfvmjtt4sij l3; /* items */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_node1_gpsjtpc {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* rest */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_node2_b4qpqat {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* rest */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_node_dm1r8dn {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* rest */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_push_attrs_a5l439c {
    gm_frame h;
    gm_tkacitepg5fk0 l4; /* a */
    gm_b0_1 ret;
};
struct gm_fr_push_mjiecfq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_q1n4vfn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_render_7k3fqtk {
    gm_frame h;
    gm_trqfvmjtt4sij l13; /* text */
    gm_b0_1 ret;
};
struct gm_fr_str_lit_a2k13t3 {
    gm_frame h;
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_to_decimal_8bshn5b {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_unop_name_j99tcv9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_visibility_u2ipb12 {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_write_v26t591 {
    gm_frame h;
    gm_tngtuiuskn938 l0; /* r */
    gm_b0_1 ret;
};
__attribute__((aligned(4))) gm_b16_8 gm_f_assign_op_name_8crhefq(void *env, gm_node *cx, gm_node *inst, gm_tjsp7bhdn2e8j a0);
inline __attribute__((aligned(4))) void gm_f_atom_of_bytes_dj32elq(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_binop_name_1d6k17q(gm_ts6oqppjh0ba3 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_binop_text_0ljfc0r(gm_ts6oqppjh0ba3 a0);
__attribute__((aligned(4))) uint64_t gm_f_bits_lr3of4i(const void * a0);
inline __attribute__((aligned(4))) void gm_f_bnode_hu9fd4q(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) uint64_t gm_f_char_count_76unqru(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_const_type_o8v21gi(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_dump_arg_9iv8pdv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_arm_8jsad7u(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_attr_qdd7k06(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_binding_b27qkdk(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_block_5utjqg0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_clause_kje51q9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_cond_cu0s815(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_constraints_68aa75n(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_dump_effect_lit_4vqnm1n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_effects_4fqcm0g(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_dump_expr_l3bbdps(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_dump_file_cno3fos(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_dump_fn_lit_tchlprc(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_fn_sig_4ip3qer(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_dump_foreign_member_vrht12f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_handler_decl_htmrmsf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_if_3qo5nul(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_item_bs3lq5m(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_items_atcioo9(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_dump_param_kr39os0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_params_vfgaabj(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_dump_pat_arg_ai8l7kq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_pattern_q6u5c24(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_stmt_tfqg5dm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_struct_lit_n9dqlnm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_struct_member_q034tdn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_tuple_elem_bul8rgi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_union_lit_leu6qp2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_union_member_4lopa45(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_when_items_16tgm3i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_when_stmt_hdq14ev(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_bjhhdfn(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_escape_bytes_25mo226(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_i72a9oi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_fits_mco2o3v(void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_flat_hstd39j(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_float_suffix_7g3bh9c(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_32n178h(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c0h6o29(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ii9pvls(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s4n90cc(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) void gm_f_ident_sx_kd0v352(void *gm_out, const void * a0);
__attribute__((aligned(4))) gm_tvul7d1mdc2eq gm_f_ident_sx_kd0v352_c(gm_t08olq97rscn3 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_integer_ab2ohk2(const void * a0);
inline __attribute__((aligned(4))) void gm_f_list_ccsq5cl(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_make_list_cicccjr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, uint8_t a2);
inline __attribute__((aligned(4))) void gm_f_node1_gpsjtpc(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) void gm_f_node2_b4qpqat(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, const void * a2);
inline __attribute__((aligned(4))) void gm_f_node_dm1r8dn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_attrs_a5l439c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_mjiecfq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_q1n4vfn(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_render_7k3fqtk(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_str_lit_a2k13t3(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_unop_name_j99tcv9(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) void gm_f_visibility_u2ipb12(void *gm_out, gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) gm_th2lqbo77pvsc gm_f_visibility_u2ipb12_c(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_v26t591(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
extern const uint8_t gm_s0gu0jo9fq1ca[11];
extern const uint8_t gm_s0i3i86nphpsh[6];
extern const uint8_t gm_s0jho24omhfui[7];
extern const uint8_t gm_s0l81imssm78p[7];
extern const uint8_t gm_s0mm4r75od12l[7];
extern const uint8_t gm_s11b339fv56g1[13];
extern const uint8_t gm_s167ok8osvuve[11];
extern const uint8_t gm_s19ndlkgdtviu[6];
extern const uint8_t gm_s1jboc8lkvac0[6];
extern const uint8_t gm_s1k3lfare8sei[4];
extern const uint8_t gm_s1m38bo3naic1[8];
extern const uint8_t gm_s20t5qopq8n9u[5];
extern const uint8_t gm_s252dj7ek002d[8];
extern const uint8_t gm_s277jq8ulrihr[7];
extern const uint8_t gm_s283bs8hsleb3[9];
extern const uint8_t gm_s2f5ea3l0ep8h[9];
extern const uint8_t gm_s3bakerohlr2a[3];
extern const uint8_t gm_s3brj349ts8fs[9];
extern const uint8_t gm_s3ia9jm7npe6t[10];
extern const uint8_t gm_s3r7cg0hbrkdg[17];
extern const uint8_t gm_s3s50a53ci7rk[7];
extern const uint8_t gm_s3t7gv740qicd[10];
extern const uint8_t gm_s420tm9ua7ggg[4];
extern const uint8_t gm_s4cess8gum6i7[6];
extern const uint8_t gm_s4dis7c905evg[10];
extern const uint8_t gm_s4fd35uidvgkn[4];
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s579fb7l5l6df[3];
extern const uint8_t gm_s5dbqnns2epkg[6];
extern const uint8_t gm_s5qkai093c1q0[6];
extern const uint8_t gm_s5rv6umk4akl0[6];
extern const uint8_t gm_s66uvortgrtsg[4];
extern const uint8_t gm_s688e8m4pgcda[6];
extern const uint8_t gm_s6groq37ram3h[6];
extern const uint8_t gm_s6pilvbjelm5p[4];
extern const uint8_t gm_s76ud0alkjfse[4];
extern const uint8_t gm_s79a8ngj68lbf[5];
extern const uint8_t gm_s79s3h98matgr[6];
extern const uint8_t gm_s7dkbj8tvt9e3[7];
extern const uint8_t gm_s7ntlu0vonte9[12];
extern const uint8_t gm_s7oshd2r65q05[8];
extern const uint8_t gm_s7s32h358ordg[6];
extern const uint8_t gm_s80ddhqa1o9i9[7];
extern const uint8_t gm_s8aj3oag1l1u0[14];
extern const uint8_t gm_s8av3ru5o85v4[6];
extern const uint8_t gm_s8e72gdumihb1[7];
extern const uint8_t gm_s8m5q4i8uoe5j[6];
extern const uint8_t gm_s8p1h96ji9kh0[6];
extern const uint8_t gm_s8rsdirj4dmun[4];
extern const uint8_t gm_s929lennfd3g6[5];
extern const uint8_t gm_s9es2tos1bhfp[5];
extern const uint8_t gm_s9r64t1166q1f[5];
extern const uint8_t gm_sa26g0ksgdkma[10];
extern const uint8_t gm_samlp70hmirme[3];
extern const uint8_t gm_saufuk3rs2i2m[15];
extern const uint8_t gm_sb88rajuutaep[4];
extern const uint8_t gm_sbiv3c5qa6ipi[6];
extern const uint8_t gm_sc49g68j2cekh[7];
extern const uint8_t gm_scc8p0a9eachg[4];
extern const uint8_t gm_scqusp7lgvp02[4];
extern const uint8_t gm_scvhpklutvpjg[4];
extern const uint8_t gm_sd4qrpv3lpilp[4];
extern const uint8_t gm_sd9regb2pbgv1[8];
extern const uint8_t gm_sdl8mgtvebfcs[3];
extern const uint8_t gm_se31bb9e7icn2[11];
extern const uint8_t gm_seb76g152eseg[4];
extern const uint8_t gm_sehko5bb96s6p[5];
extern const uint8_t gm_ser8ip7vtbv6c[9];
extern const uint8_t gm_ses9qtp6kdd22[8];
extern const uint8_t gm_sf3ii7gekd9ll[13];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfkmkcagsnqnb[7];
extern const uint8_t gm_sg1h22ve4uqmq[4];
extern const uint8_t gm_sg3kpa3h16no3[7];
extern const uint8_t gm_sgbumttiou4de[8];
extern const uint8_t gm_sgf1euukkdve3[14];
extern const uint8_t gm_sgmcjv273u32m[11];
extern const uint8_t gm_sgs4qi36v3o5v[8];
extern const uint8_t gm_sh0j2ggs1vvoa[2];
extern const uint8_t gm_sh4e4kqha06b3[7];
extern const uint8_t gm_sh4niqnmh73co[6];
extern const uint8_t gm_shhr1hlq1ethc[4];
extern const uint8_t gm_shmknkannurll[5];
extern const uint8_t gm_shnig5tqtdedi[4];
extern const uint8_t gm_shofa8pdml9fb[13];
extern const uint8_t gm_shs3nem6t7u8g[4];
extern const uint8_t gm_sic5vsema0r36[8];
extern const uint8_t gm_sj0a5a8ppusus[9];
extern const uint8_t gm_sjjc564tiep5s[13];
extern const uint8_t gm_sjkj5g78lejrj[4];
extern const uint8_t gm_sjnl36ocas0o1[11];
extern const uint8_t gm_sjqs7q3ostqbm[4];
extern const uint8_t gm_sk5s72mtujop8[5];
extern const uint8_t gm_sk83con0mdsfe[6];
extern const uint8_t gm_skissj10nclhr[6];
extern const uint8_t gm_sl4ns6hobicht[6];
extern const uint8_t gm_sl55obh2ok05j[4];
extern const uint8_t gm_sl5jkfh6104lp[5];
extern const uint8_t gm_sl9nvct67or45[3];
extern const uint8_t gm_sllcm1pqagh28[6];
extern const uint8_t gm_sltau19rt9o73[8];
extern const uint8_t gm_sm56lhobvb6g5[6];
extern const uint8_t gm_sm8obe455p2d9[3];
extern const uint8_t gm_sm8si2u0a1u17[5];
extern const uint8_t gm_sm9e81djuncnu[4];
extern const uint8_t gm_sm9i8cvoma5i7[8];
extern const uint8_t gm_smedhknhdrf46[11];
extern const uint8_t gm_smglbbtmdmip2[6];
extern const uint8_t gm_smimi08sfrg0n[5];
extern const uint8_t gm_smu48daue2qai[6];
extern const uint8_t gm_sn581p3lbgrjg[9];
extern const uint8_t gm_sn6sqlran7h3r[7];
extern const uint8_t gm_snas2pfnujj1i[15];
extern const uint8_t gm_snftglmif3ta2[11];
extern const uint8_t gm_so0ilvhoi1hom[5];
extern const uint8_t gm_so8qnkabacf8o[5];
extern const uint8_t gm_sobcm12sogdng[5];
extern const uint8_t gm_sofbtko7t8taa[5];
extern const uint8_t gm_sogehh8t1m7tn[6];
extern const uint8_t gm_soi4hbchhjloe[4];
extern const uint8_t gm_spbv5h8c0ukao[5];
extern const uint8_t gm_spj9t9b8lqlpp[8];
extern const uint8_t gm_spl4qnmq2arsc[13];
extern const uint8_t gm_sqbhgmmp8kn4m[3];
extern const uint8_t gm_sqflguscq1uc5[6];
extern const uint8_t gm_sqpev88g6capg[9];
extern const uint8_t gm_sqqajgod2bb4o[4];
extern const uint8_t gm_sqrfl54mgc34i[8];
extern const uint8_t gm_squ5nrnqo0b0l[6];
extern const uint8_t gm_squedv51820an[5];
extern const uint8_t gm_sr31o7m0aohvd[9];
extern const uint8_t gm_sr899mamktpvo[7];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srck6bk8q21r07v[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_srfagufvviad7[6];
extern const uint8_t gm_srj7urnaf6a1u[9];
extern const uint8_t gm_srltb43nuabaq[5];
extern const uint8_t gm_srq9bjb7d7qo7[15];
extern const uint8_t gm_srri8c6al1v1g[5];
extern const uint8_t gm_ss496b65r9omj[6];
extern const uint8_t gm_ssbg0bg772d67[5];
extern const uint8_t gm_sskduiq2hlj37[3];
extern const uint8_t gm_ssqg2h6hrn099[9];
extern const uint8_t gm_stugmrojdno85[6];
extern const uint8_t gm_su137hja0ebcd[6];
extern const uint8_t gm_suctgno4l10a5[9];
extern const uint8_t gm_sugq7dl55ocon[7];
extern const uint8_t gm_sukutl224cgkm[8];
extern const uint8_t gm_sup2jn5hml593[6];
extern const uint8_t gm_sv0fbf330lmcd[8];
extern const uint8_t gm_svqdrhms9i231[7];
extern const uint8_t gm_svvuql4te1jp4[9];
extern const gm_tmpl gm_tpl3melp777ubs8;
extern const gm_tmpl gm_tpli0tmonaamd45;
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const gm_tmpl gm_tplr35nagqnpmad;
inline __attribute__((aligned(4))) void gm_f_atom_of_bytes_dj32elq(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_atom_of_bytes_dj32elq F;
    gm_b16_8 gm_l0; /* bytes */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_uvfu1k1((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    gm_b16_8 t3 = gm_l0;
    void * t4 = (void *)((uint8_t *)&F.l1);
    gm_b0_1 t5 = gm_f_escape_bytes_25mo226((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 8), t7);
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
inline __attribute__((aligned(4))) void gm_f_bnode_hu9fd4q(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1) {
    struct gm_fr_bnode_hu9fd4q F;
    gm_b16_8 gm_l0; /* head */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_b16_8 t2 = gm_l0;
    gm_trqfvmjtt4sij t3 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
    gm_f_make_list_cicccjr((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t2, &t3, ((uint8_t)1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_bjhhdfn(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_bjhhdfn F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_i72a9oi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_i72a9oi F;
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
        gm_b0_1 t15 = gm_f_regrow_q1n4vfn((void *)NULL, cx, NULL, t12, t13, t14);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_32n178h(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_32n178h F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c0h6o29(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_c0h6o29 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scqusp7lgvp02));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplr35nagqnpmad), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ii9pvls(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ii9pvls F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sl55obh2ok05j));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl3melp777ubs8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s4n90cc(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_s4n90cc F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sd4qrpv3lpilp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli0tmonaamd45), t3);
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
inline __attribute__((aligned(4))) void gm_f_ident_sx_kd0v352(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ident_sx_kd0v352 F;
    gm_t08olq97rscn3 gm_l0; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = GM_LD(gm_b16_8, ((uint8_t *)a0));
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 0), ((uint8_t)0ULL));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 8), t2);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_integer_ab2ohk2(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_integer_ab2ohk2 F;
    GM_STACK_CHECK_SHALLOW(&F, 11u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_bits_lr3of4i(&(*(gm_tbci5ospk5nnn *)(((uint8_t *)a0) + 48)));
    uint8_t t3 = ((t2 == ((uint64_t)1ULL)));
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_list_ccsq5cl(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ccsq5cl F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_bjhhdfn();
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
inline __attribute__((aligned(4))) void gm_f_node1_gpsjtpc(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1) {
    struct gm_fr_node1_gpsjtpc F;
    gm_b16_8 gm_l0; /* head */
    gm_tvul7d1mdc2eq gm_l1; /* x */
    GM_STACK_CHECK(&F, 152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_ccsq5cl((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t4 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t3, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t5 = gm_l0;
        gm_trqfvmjtt4sij t6 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t5, &t6);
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
inline __attribute__((aligned(4))) void gm_f_node_dm1r8dn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1) {
    struct gm_fr_node_dm1r8dn F;
    gm_b16_8 gm_l0; /* head */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_b16_8 t2 = gm_l0;
    gm_trqfvmjtt4sij t3 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
    gm_f_make_list_cicccjr((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t2, &t3, ((uint8_t)0));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_mjiecfq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_mjiecfq F;
    void * gm_l0; /* l */
    gm_tvul7d1mdc2eq gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_bjhhdfn();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_q1n4vfn((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_q1n4vfn(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_q1n4vfn F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_v26t591(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1) {
    struct gm_fr_write_v26t591 F;
    void * gm_l1; /* out */
    GM_STACK_CHECK(&F, 33u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    {
        void * t2 = gm_l1;
        gm_b0_1 t3 = gm_f_write_decimal_ke367ab((void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l0)), t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint8_t t4 = gm_f_is_integer_ab2ohk2(&(*(gm_tngtuiuskn938 *)((uint8_t *)&F.l0)));
        if (t4) {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
    }
    void * t5 = gm_l1;
    gm_b0_1 t6 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t5, ((uint8_t)47ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t7 = gm_l1;
        gm_b0_1 t8 = gm_f_write_decimal_ke367ab((void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)(((uint8_t *)&F.l0) + 48)), t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_assign_op_name_8crhefq(void *env, gm_node *cx, gm_node *inst, gm_tjsp7bhdn2e8j a0) {
    struct gm_fr_assign_op_name_8crhefq F;
    gm_tjsp7bhdn2e8j gm_l0; /* op */
    gm_ts6oqppjh0ba3 gm_l1; /* b */
    GM_STACK_CHECK(&F, 157u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l2;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)0ULL));
            if (!t6) {
                goto gm_lb2;
            }
            gm_b16_8 t7;
            GM_ST(void *, (uint8_t *)&t7, (void *)(gm_sh0j2ggs1vvoa));
            GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(1));
            gm_l2 = t7;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)1ULL));
            if (!t9) {
                goto gm_lb3;
            }
            gm_ts6oqppjh0ba3 t10 = GM_LD(gm_ts6oqppjh0ba3, (((uint8_t *)&gm_l0) + 1));
            gm_l1 = t10;
            gm_ts6oqppjh0ba3 t11 = gm_l1;
            gm_b16_8 t12 = gm_f_binop_text_0ljfc0r(t11);
            gm_tnpifv20irnph t13;
            GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t12);
            gm_b16_8 t14 = gm_f_format_ii9pvls((void *)NULL, cx, NULL, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
            gm_l2 = t15;
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 173, 61);
    }
gm_lb1:;
    gm_b16_8 t16 = gm_l2;
    F.ret = t16;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void gm_f_atom_of_bytes_dj32elq(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_binop_name_1d6k17q(gm_ts6oqppjh0ba3 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_binop_name_1d6k17q F;
    gm_ts6oqppjh0ba3 gm_l0; /* op */
    GM_STACK_CHECK_SHALLOW(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)13ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8;
            GM_ST(void *, (uint8_t *)&t8, (void *)(gm_s3s50a53ci7rk));
            GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(6));
            gm_l1 = t8;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)15ULL));
            if (!t10) {
                goto gm_lb3;
            }
            gm_b16_8 t11;
            GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sh4e4kqha06b3));
            GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(6));
            gm_l1 = t11;
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_ts6oqppjh0ba3 t12 = gm_l0;
            gm_b16_8 t13 = gm_f_binop_text_0ljfc0r(t12);
            gm_l1 = t13;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 158, 42);
    }
gm_lb1:;
    gm_b16_8 t14 = gm_l1;
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void gm_f_bnode_hu9fd4q(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_const_type_o8v21gi(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1, void * a2) {
    struct gm_fr_const_type_o8v21gi F;
    gm_b16_8 gm_l0; /* head */
    uint8_t gm_l1; /* is_const */
    void * gm_l2; /* inner */
    GM_STACK_CHECK(&F, 226u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_ccsq5cl((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t2;
    }
    uint8_t t3 = gm_l1;
    if (t3) {
        void * t4 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_stugmrojdno85));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(5));
        gm_tvul7d1mdc2eq t6;
        GM_ST(uint8_t, (uint8_t *)&t6 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t6 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t6 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t6 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t6 + 8), t5);
        gm_b0_1 t7 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t4, &t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t8 = (void *)((uint8_t *)&F.l3);
        void * t9 = gm_l2;
        gm_tvul7d1mdc2eq t10;
        gm_f_dump_expr_l3bbdps((void *)&t10, (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t11 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t8, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t12 = gm_l0;
        gm_trqfvmjtt4sij t13 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t12, &t13);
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
inline __attribute__((aligned(4))) void gm_f_dump_arg_9iv8pdv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_arg_9iv8pdv F;
    void * gm_l0; /* a */
    gm_t08olq97rscn3 gm_l2; /* n */
    GM_STACK_CHECK(&F, 238u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l5;
    void * t6 = gm_l0;
    {
        {
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)t6) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)0ULL));
            if (!t8) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l1), (((uint8_t *)t6) + 8), 96);
            }
            {
                void * t9 = (void *)((uint8_t *)&F.l1);
                gm_f_dump_expr_l3bbdps((void *)&gm_l5, (void *)NULL, cx, NULL, t9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t6) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)1ULL));
            if (!t11) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&gm_l2), (((uint8_t *)t6) + 8), 32);
            }
            {
                memmove(((uint8_t *)&F.l3), ((((uint8_t *)t6) + 8) + 32), 96);
            }
            {
                gm_b16_8 t12;
                GM_ST(void *, (uint8_t *)&t12, (void *)(gm_s19ndlkgdtviu));
                GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(5));
                gm_tvul7d1mdc2eq t13;
                gm_f_ident_sx_kd0v352((void *)&t13, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l2)));
                void * t14 = (void *)((uint8_t *)&F.l3);
                gm_tvul7d1mdc2eq t15;
                gm_f_dump_expr_l3bbdps((void *)&t15, (void *)NULL, cx, NULL, t14);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node2_b4qpqat((void *)&gm_l5, (void *)NULL, cx, NULL, t12, &t13, &t15);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)t6) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)2ULL));
            if (!t17) {
                goto gm_lb4;
            }
            {
                memmove(((uint8_t *)&F.l4), (((uint8_t *)t6) + 8), 96);
            }
            {
                gm_b16_8 t18;
                GM_ST(void *, (uint8_t *)&t18, (void *)(gm_s80ddhqa1o9i9));
                GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(6));
                void * t19 = (void *)((uint8_t *)&F.l4);
                gm_tvul7d1mdc2eq t20;
                gm_f_dump_expr_l3bbdps((void *)&t20, (void *)NULL, cx, NULL, t19);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc((void *)&gm_l5, (void *)NULL, cx, NULL, t18, &t20);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 515, 52);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l5), 32);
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
inline __attribute__((aligned(4))) void gm_f_dump_arm_8jsad7u(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_arm_8jsad7u F;
    void * gm_l0; /* a */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    void * gm_l6; /* g */
    GM_STACK_CHECK(&F, 530u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t9;
        gm_f_list_ccsq5cl((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t9;
    }
    void * t10 = gm_l0;
    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)t10));
    gm_l2 = t11;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t17 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t15) + (uintptr_t)t17 * 64), 64);
                        }
                        {
                            void * t18 = (void *)((uint8_t *)&F.l1);
                            void * t19 = (void *)((uint8_t *)&F.l4);
                            gm_tvul7d1mdc2eq t20;
                            gm_f_dump_pattern_q6u5c24((void *)&t20, (void *)NULL, cx, NULL, t19);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t21 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t18, &t20);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 539, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t22 = gm_l3;
            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
            uint64_t t25 = r23;
            gm_l3 = t25;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t26;
        gm_f_list_ccsq5cl((void *)&t26, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t26;
    }
    {
        void * t27 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t28;
        GM_ST(void *, (uint8_t *)&t28, (void *)(gm_so0ilvhoi1hom));
        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(4));
        gm_tvul7d1mdc2eq t29;
        gm_f_node_dm1r8dn((void *)&t29, (void *)NULL, cx, NULL, t28, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t30 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t27, &t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            void * t31 = gm_l0;
            uint8_t t32 = (uint8_t)(GM_LD(void *, (((uint8_t *)t31) + 16)) != 0);
            if (!t32) {
                goto gm_lb7;
            }
            void * t33 = GM_LD(void *, (((uint8_t *)t31) + 16));
            gm_l6 = t33;
            {
                void * t34 = (void *)((uint8_t *)&F.l5);
                gm_b16_8 t35;
                GM_ST(void *, (uint8_t *)&t35, (void *)(gm_sqflguscq1uc5));
                GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(5));
                void * t36 = gm_l6;
                gm_tvul7d1mdc2eq t37;
                gm_f_dump_expr_l3bbdps((void *)&t37, (void *)NULL, cx, NULL, t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t38;
                gm_f_node1_gpsjtpc((void *)&t38, (void *)NULL, cx, NULL, t35, &t37);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t39 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t34, &t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    {
        void * t40 = (void *)((uint8_t *)&F.l5);
        void * t41 = gm_l0;
        void * t42 = GM_LD(void *, (((uint8_t *)t41) + 24));
        gm_tvul7d1mdc2eq t43;
        gm_f_dump_expr_l3bbdps((void *)&t43, (void *)NULL, cx, NULL, t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t44 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t40, &t43);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t45;
        GM_ST(void *, (uint8_t *)&t45, (void *)(gm_s76ud0alkjfse));
        GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(3));
        gm_trqfvmjtt4sij t46 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t45, &t46);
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
inline __attribute__((aligned(4))) void gm_f_dump_attr_qdd7k06(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_attr_qdd7k06 F;
    void * gm_l0; /* a */
    gm_b16_8 gm_l2; /* args */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 434u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t9;
        gm_f_list_ccsq5cl((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t9;
    }
    {
        void * t10 = (void *)((uint8_t *)&F.l1);
        void * t11 = gm_l0;
        gm_tvul7d1mdc2eq t12;
        gm_f_ident_sx_kd0v352((void *)&t12, &(*(gm_t08olq97rscn3 *)((uint8_t *)t11)));
        gm_b0_1 t13 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t10, &t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            void * t14 = gm_l0;
            uint8_t t15 = (uint8_t)(((((uint8_t *)t14) + 32))[16] != 0);
            if (!t15) {
                goto gm_lb2;
            }
            gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)t14) + 32));
            gm_l2 = t16;
            {
                gm_trqfvmjtt4sij t17;
                gm_f_list_ccsq5cl((void *)&t17, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l3 = t17;
            }
            gm_b16_8 t18 = gm_l2;
            gm_l4 = t18;
            gm_l5 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t19 = gm_l5;
                    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t21 = (t19 < t20);
                    if (!t21) {
                        goto gm_lb3;
                    }
                    {
                        void * t22 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint64_t t24 = gm_l5;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l6), (((uint8_t *)t22) + (uintptr_t)t24 * 96), 96);
                                }
                                {
                                    void * t25 = (void *)((uint8_t *)&F.l3);
                                    void * t26 = (void *)((uint8_t *)&F.l6);
                                    gm_tvul7d1mdc2eq t27;
                                    gm_f_dump_expr_l3bbdps((void *)&t27, (void *)NULL, cx, NULL, t26);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t28 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t25, &t27);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 183, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t29 = gm_l5;
                    uint64_t r30; bool o31 = __builtin_add_overflow(t29, ((uint64_t)1ULL), &r30);
                    uint64_t t32 = r30;
                    gm_l5 = t32;
                }
            }
gm_lb3:;
            {
                void * t33 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t34;
                GM_ST(void *, (uint8_t *)&t34, (void *)(gm_s20t5qopq8n9u));
                GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(4));
                gm_tvul7d1mdc2eq t35;
                gm_f_node_dm1r8dn((void *)&t35, (void *)NULL, cx, NULL, t34, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l3)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t36 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t33, &t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_b16_8 t37;
        GM_ST(void *, (uint8_t *)&t37, (void *)(gm_so8qnkabacf8o));
        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(4));
        gm_trqfvmjtt4sij t38 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t37, &t38);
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
__attribute__((aligned(4))) void gm_f_dump_binding_b27qkdk(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_binding_b27qkdk F;
    void * gm_l0; /* b */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_t08olq97rscn3 gm_l5; /* n */
    void * gm_l6; /* t */
    GM_STACK_CHECK(&F, 751u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l7;
    {
        gm_trqfvmjtt4sij t9;
        gm_f_list_ccsq5cl((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t9;
    }
    {
        void * t10 = (void *)((uint8_t *)&F.l1);
        void * t11 = gm_l0;
        gm_t9qkh0rsooc8d t12 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t11) + 32));
        uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&t12) + 0));
        uint8_t t14 = (uint8_t)((t13 == ((uint8_t)0ULL)));
        gm_t9qkh0rsooc8d t15;
        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)0ULL));
        if (t14) {
            gm_b16_8 t16;
            GM_ST(void *, (uint8_t *)&t16, (void *)(gm_stugmrojdno85));
            GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(5));
            gm_l7 = t16;
        } else {
            gm_b16_8 t17;
            GM_ST(void *, (uint8_t *)&t17, (void *)(gm_soi4hbchhjloe));
            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(3));
            gm_l7 = t17;
        }
        gm_b16_8 t18 = gm_l7;
        gm_tvul7d1mdc2eq t19;
        GM_ST(uint8_t, (uint8_t *)&t19 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t19 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t19 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t19 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 8), t18);
        gm_b0_1 t20 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t10, &t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t21 = gm_l0;
    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 8) + 8));
    uint8_t t23 = ((t22 == ((uint64_t)1ULL)));
    if (t23) {
        void * t24 = (void *)((uint8_t *)&F.l1);
        void * t25 = gm_l0;
        void * t26 = GM_LD(void *, (((uint8_t *)t25) + 8));
        uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)t25) + 8) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t27, gm_srck6bk8q21r07v, 263, 25);
        gm_tvul7d1mdc2eq t28;
        gm_f_ident_sx_kd0v352((void *)&t28, &(*(gm_t08olq97rscn3 *)(((uint8_t *)t26) + (uintptr_t)((uint64_t)0ULL) * 32)));
        gm_b0_1 t29 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t24, &t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        {
            gm_trqfvmjtt4sij t30;
            gm_f_list_ccsq5cl((void *)&t30, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l2 = t30;
        }
        void * t31 = gm_l0;
        gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 8));
        gm_l3 = t32;
        gm_l4 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t33 = gm_l4;
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t35 = (t33 < t34);
                if (!t35) {
                    goto gm_lb1;
                }
                {
                    void * t36 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t38 = gm_l4;
                    {
                        {
                            {
                                memmove(((uint8_t *)&gm_l5), (((uint8_t *)t36) + (uintptr_t)t38 * 32), 32);
                            }
                            {
                                void * t39 = (void *)((uint8_t *)&F.l2);
                                gm_tvul7d1mdc2eq t40;
                                gm_f_ident_sx_kd0v352((void *)&t40, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l5)));
                                gm_b0_1 t41 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t39, &t40);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 266, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t42 = gm_l4;
                uint64_t r43; bool o44 = __builtin_add_overflow(t42, ((uint64_t)1ULL), &r43);
                uint64_t t45 = r43;
                gm_l4 = t45;
            }
        }
gm_lb1:;
        {
            void * t46 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t47;
            GM_ST(void *, (uint8_t *)&t47, (void *)(gm_sm56lhobvb6g5));
            GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(5));
            gm_tvul7d1mdc2eq t48;
            gm_f_node_dm1r8dn((void *)&t48, (void *)NULL, cx, NULL, t47, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l2)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t49 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t46, &t48);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    {
        {
            void * t50 = gm_l0;
            uint8_t t51 = (uint8_t)(GM_LD(void *, (((uint8_t *)t50) + 24)) != 0);
            if (!t51) {
                goto gm_lb7;
            }
            void * t52 = GM_LD(void *, (((uint8_t *)t50) + 24));
            gm_l6 = t52;
            {
                void * t53 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t54;
                GM_ST(void *, (uint8_t *)&t54, (void *)(gm_sqbhgmmp8kn4m));
                GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(2));
                void * t55 = gm_l6;
                gm_tvul7d1mdc2eq t56;
                gm_f_dump_expr_l3bbdps((void *)&t56, (void *)NULL, cx, NULL, t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t57;
                gm_f_node1_gpsjtpc((void *)&t57, (void *)NULL, cx, NULL, t54, &t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t58 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t53, &t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    {
        void * t59 = (void *)((uint8_t *)&F.l1);
        void * t60 = gm_l0;
        void * t61 = GM_LD(void *, (((uint8_t *)t60) + 40));
        gm_tvul7d1mdc2eq t62;
        gm_f_dump_expr_l3bbdps((void *)&t62, (void *)NULL, cx, NULL, t61);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t63 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t59, &t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t64;
        GM_ST(void *, (uint8_t *)&t64, (void *)(gm_s1m38bo3naic1));
        GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(7));
        gm_trqfvmjtt4sij t65 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t64, &t65);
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
inline __attribute__((aligned(4))) void gm_f_dump_block_5utjqg0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_block_5utjqg0 F;
    void * gm_l0; /* b */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 257u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_ccsq5cl((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t7;
    }
    void * t8 = gm_l0;
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)t8) + 8));
    gm_l2 = t9;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l3;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t15 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t13) + (uintptr_t)t15 * 144), 144);
                        }
                        {
                            void * t16 = (void *)((uint8_t *)&F.l1);
                            void * t17 = (void *)((uint8_t *)&F.l4);
                            gm_tvul7d1mdc2eq t18;
                            gm_f_dump_stmt_tfqg5dm((void *)&t18, (void *)NULL, cx, NULL, t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t19 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t16, &t18);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 276, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t20 = gm_l3;
            uint64_t r21; bool o22 = __builtin_add_overflow(t20, ((uint64_t)1ULL), &r21);
            uint64_t t23 = r21;
            gm_l3 = t23;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t24;
        GM_ST(void *, (uint8_t *)&t24, (void *)(gm_s688e8m4pgcda));
        GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(5));
        gm_trqfvmjtt4sij t25 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t24, &t25);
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
inline __attribute__((aligned(4))) void gm_f_dump_clause_kje51q9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_clause_kje51q9 F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_t08olq97rscn3 gm_l4; /* p */
    GM_STACK_CHECK(&F, 481u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_ccsq5cl((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t7;
    }
    void * t8 = gm_l0;
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)t8) + 32));
    gm_l2 = t9;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l3;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t15 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&gm_l4), (((uint8_t *)t13) + (uintptr_t)t15 * 32), 32);
                        }
                        {
                            void * t16 = (void *)((uint8_t *)&F.l1);
                            gm_tvul7d1mdc2eq t17;
                            gm_f_ident_sx_kd0v352((void *)&t17, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l4)));
                            gm_b0_1 t18 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t16, &t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 243, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l3;
            uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)1ULL), &r20);
            uint64_t t22 = r20;
            gm_l3 = t22;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t23;
        gm_f_list_ccsq5cl((void *)&t23, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t23;
    }
    {
        void * t24 = (void *)((uint8_t *)&F.l5);
        void * t25 = gm_l0;
        gm_tvul7d1mdc2eq t26;
        gm_f_ident_sx_kd0v352((void *)&t26, &(*(gm_t08olq97rscn3 *)((uint8_t *)t25)));
        gm_b0_1 t27 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t24, &t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t28 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t29;
        GM_ST(void *, (uint8_t *)&t29, (void *)(gm_sfkmkcagsnqnb));
        GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(6));
        gm_tvul7d1mdc2eq t30;
        gm_f_node_dm1r8dn((void *)&t30, (void *)NULL, cx, NULL, t29, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t31 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t28, &t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t32 = (void *)((uint8_t *)&F.l5);
        void * t33 = gm_l0;
        void * t34 = GM_LD(void *, (((uint8_t *)t33) + 48));
        gm_tvul7d1mdc2eq t35;
        gm_f_dump_expr_l3bbdps((void *)&t35, (void *)NULL, cx, NULL, t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t36 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t32, &t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t37;
        GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s7dkbj8tvt9e3));
        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(6));
        gm_trqfvmjtt4sij t38 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t37, &t38);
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
inline __attribute__((aligned(4))) void gm_f_dump_cond_cu0s815(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_cond_cu0s815 F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    void * gm_l6; /* value */
    void * gm_l7; /* e */
    GM_STACK_CHECK(&F, 389u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l8;
    {
        gm_trqfvmjtt4sij t10;
        gm_f_list_ccsq5cl((void *)&t10, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t10;
    }
    void * t11 = gm_l0;
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)t11));
    gm_l2 = t12;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t13 = gm_l3;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t18 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t16) + (uintptr_t)t18 * 80), 80);
                        }
                        {
                            void * t19 = (void *)((uint8_t *)&F.l1);
                            {
                                {
                                    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                    uint8_t t21 = (uint8_t)(t20 == ((uint8_t)0ULL));
                                    if (!t21) {
                                        goto gm_lb7;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l5), (((uint8_t *)&F.l4) + 8), 64);
                                    }
                                    void * t22 = GM_LD(void *, ((((uint8_t *)&F.l4) + 8) + 64));
                                    gm_l6 = t22;
                                    {
                                        gm_b16_8 t23;
                                        GM_ST(void *, (uint8_t *)&t23, (void *)(gm_shmknkannurll));
                                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(4));
                                        void * t24 = (void *)((uint8_t *)&F.l5);
                                        gm_tvul7d1mdc2eq t25;
                                        gm_f_dump_pattern_q6u5c24((void *)&t25, (void *)NULL, cx, NULL, t24);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t26 = gm_l6;
                                        gm_tvul7d1mdc2eq t27;
                                        gm_f_dump_expr_l3bbdps((void *)&t27, (void *)NULL, cx, NULL, t26);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_f_node2_b4qpqat((void *)&gm_l8, (void *)NULL, cx, NULL, t23, &t25, &t27);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                    uint8_t t29 = (uint8_t)(t28 == ((uint8_t)1ULL));
                                    if (!t29) {
                                        goto gm_lb8;
                                    }
                                    void * t30 = GM_LD(void *, (((uint8_t *)&F.l4) + 8));
                                    gm_l7 = t30;
                                    void * t31 = gm_l7;
                                    gm_f_dump_expr_l3bbdps((void *)&gm_l8, (void *)NULL, cx, NULL, t31);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb6;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 334, 16);
                            }
gm_lb6:;
                            gm_b0_1 t32 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t19, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 333, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t33 = gm_l3;
            uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
            uint64_t t36 = r34;
            gm_l3 = t36;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t37;
        GM_ST(void *, (uint8_t *)&t37, (void *)(gm_sobcm12sogdng));
        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(4));
        gm_trqfvmjtt4sij t38 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t37, &t38);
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
inline __attribute__((aligned(4))) void gm_f_dump_constraints_68aa75n(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_dump_constraints_68aa75n F;
    gm_b16_8 gm_l0; /* cs */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        memset(&(*(gm_t4eh5qkgoio6s *)gm_out), 0, sizeof (*(gm_t4eh5qkgoio6s *)gm_out));
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t9;
        gm_f_list_ccsq5cl((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t9;
    }
    gm_b16_8 t10 = gm_l0;
    gm_l2 = t10;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t11 = gm_l3;
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                void * t14 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t16 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t14) + (uintptr_t)t16 * 56), 56);
                        }
                        {
                            void * t17 = (void *)((uint8_t *)&F.l1);
                            gm_b16_8 t18;
                            GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sjnl36ocas0o1));
                            GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(10));
                            gm_tvul7d1mdc2eq t19;
                            gm_f_ident_sx_kd0v352((void *)&t19, &(*(gm_t08olq97rscn3 *)((uint8_t *)&F.l4)));
                            void * t20 = GM_LD(void *, (((uint8_t *)&F.l4) + 32));
                            gm_tvul7d1mdc2eq t21;
                            gm_f_dump_expr_l3bbdps((void *)&t21, (void *)NULL, cx, NULL, t20);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tvul7d1mdc2eq t22;
                            gm_f_node2_b4qpqat((void *)&t22, (void *)NULL, cx, NULL, t18, &t19, &t21);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t23 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t17, &t22);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 580, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t24 = gm_l3;
            uint64_t r25; bool o26 = __builtin_add_overflow(t24, ((uint64_t)1ULL), &r25);
            uint64_t t27 = r25;
            gm_l3 = t27;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t28;
        GM_ST(void *, (uint8_t *)&t28, (void *)(gm_smglbbtmdmip2));
        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(5));
        gm_tvul7d1mdc2eq t29;
        gm_f_node_dm1r8dn((void *)&t29, (void *)NULL, cx, NULL, t28, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t4eh5qkgoio6s *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t4eh5qkgoio6s *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t4eh5qkgoio6s *)gm_out) + 36, 0);
        GM_ST(gm_tvul7d1mdc2eq, ((uint8_t *)&(*(gm_t4eh5qkgoio6s *)gm_out)), t29);
        ((uint8_t *)&(*(gm_t4eh5qkgoio6s *)gm_out))[32] = 1;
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
__attribute__((aligned(4))) void gm_f_dump_effect_lit_4vqnm1n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_effect_lit_4vqnm1n F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l2; /* p */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l6; /* kind */
    void * gm_l8; /* r */
    void * gm_l9; /* d */
    GM_STACK_CHECK(&F, 882u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t17;
        gm_f_list_ccsq5cl((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t17;
    }
    {
        {
            void * t18 = gm_l0;
            uint8_t t19 = (uint8_t)((((uint8_t *)t18))[16] != 0);
            if (!t19) {
                goto gm_lb2;
            }
            gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)t18));
            gm_l2 = t20;
            void * t21 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t22 = gm_l2;
            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
            gm_tvul7d1mdc2eq t24;
            gm_f_dump_params_vfgaabj((void *)&t24, (void *)NULL, cx, NULL, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t25 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t21, &t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t26 = gm_l0;
    gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)t26) + 24));
    gm_l3 = t27;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t28 = gm_l4;
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t30 = (t28 < t29);
            if (!t30) {
                goto gm_lb3;
            }
            {
                void * t31 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t33 = gm_l4;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t31) + (uintptr_t)t33 * 88), 88);
                        }
                        {
                            {
                                uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)&F.l5) + 32) + 0));
                                uint8_t t35 = (uint8_t)(t34 == ((uint8_t)0ULL));
                                if (!t35) {
                                    goto gm_lb9;
                                }
                                gm_b16_8 t36;
                                GM_ST(void *, (uint8_t *)&t36, (void *)(gm_s579fb7l5l6df));
                                GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(2));
                                gm_l6 = t36;
                                goto gm_lb8;
                            }
gm_lb9:;
                            {
                                uint8_t t37 = GM_LD(uint8_t, ((((uint8_t *)&F.l5) + 32) + 0));
                                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)1ULL));
                                if (!t38) {
                                    goto gm_lb10;
                                }
                                gm_b16_8 t39;
                                GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sb88rajuutaep));
                                GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(3));
                                gm_l6 = t39;
                                goto gm_lb8;
                            }
gm_lb10:;
                            {
                                uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)&F.l5) + 32) + 0));
                                uint8_t t41 = (uint8_t)(t40 == ((uint8_t)2ULL));
                                if (!t41) {
                                    goto gm_lb11;
                                }
                                gm_b16_8 t42;
                                GM_ST(void *, (uint8_t *)&t42, (void *)(gm_s66uvortgrtsg));
                                GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(3));
                                gm_l6 = t42;
                                goto gm_lb8;
                            }
gm_lb11:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 669, 17);
                        }
gm_lb8:;
                        {
                            gm_trqfvmjtt4sij t43;
                            gm_f_list_ccsq5cl((void *)&t43, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l7 = t43;
                        }
                        {
                            void * t44 = (void *)((uint8_t *)&F.l7);
                            gm_tvul7d1mdc2eq t45;
                            gm_f_ident_sx_kd0v352((void *)&t45, &(*(gm_t08olq97rscn3 *)((uint8_t *)&F.l5)));
                            gm_b0_1 t46 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t44, &t45);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t47 = (void *)((uint8_t *)&F.l7);
                            gm_b16_8 t48 = gm_l6;
                            gm_tvul7d1mdc2eq t49;
                            GM_ST(uint8_t, (uint8_t *)&t49 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t49 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t49 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t49 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_b16_8, ((uint8_t *)&t49 + 8), t48);
                            gm_b0_1 t50 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t47, &t49);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t51 = (void *)((uint8_t *)&F.l7);
                            gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
                            gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
                            gm_tvul7d1mdc2eq t54;
                            gm_f_dump_params_vfgaabj((void *)&t54, (void *)NULL, cx, NULL, t53);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t55 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t51, &t54);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            {
                                uint8_t t56 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l5) + 56)) != 0);
                                if (!t56) {
                                    goto gm_lb13;
                                }
                                void * t57 = GM_LD(void *, (((uint8_t *)&F.l5) + 56));
                                gm_l8 = t57;
                                {
                                    void * t58 = (void *)((uint8_t *)&F.l7);
                                    gm_b16_8 t59;
                                    GM_ST(void *, (uint8_t *)&t59, (void *)(gm_s1k3lfare8sei));
                                    GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(3));
                                    void * t60 = gm_l8;
                                    gm_tvul7d1mdc2eq t61;
                                    gm_f_dump_expr_l3bbdps((void *)&t61, (void *)NULL, cx, NULL, t60);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tvul7d1mdc2eq t62;
                                    gm_f_node1_gpsjtpc((void *)&t62, (void *)NULL, cx, NULL, t59, &t61);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t63 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t58, &t62);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb12;
                            }
gm_lb13:;
                        }
gm_lb12:;
                        {
                            {
                                uint8_t t64 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l5) + 64)) != 0);
                                if (!t64) {
                                    goto gm_lb15;
                                }
                                void * t65 = GM_LD(void *, (((uint8_t *)&F.l5) + 64));
                                gm_l9 = t65;
                                {
                                    void * t66 = (void *)((uint8_t *)&F.l7);
                                    gm_b16_8 t67;
                                    GM_ST(void *, (uint8_t *)&t67, (void *)(gm_ses9qtp6kdd22));
                                    GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(7));
                                    void * t68 = gm_l9;
                                    gm_tvul7d1mdc2eq t69;
                                    gm_f_dump_expr_l3bbdps((void *)&t69, (void *)NULL, cx, NULL, t68);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tvul7d1mdc2eq t70;
                                    gm_f_node1_gpsjtpc((void *)&t70, (void *)NULL, cx, NULL, t67, &t69);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t71 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t66, &t70);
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
                            void * t72 = (void *)((uint8_t *)&F.l1);
                            gm_b16_8 t73;
                            GM_ST(void *, (uint8_t *)&t73, (void *)(gm_sskduiq2hlj37));
                            GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(2));
                            gm_tvul7d1mdc2eq t74;
                            gm_f_node_dm1r8dn((void *)&t74, (void *)NULL, cx, NULL, t73, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l7)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t75 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t72, &t74);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 668, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t76 = gm_l4;
            uint64_t r77; bool o78 = __builtin_add_overflow(t76, ((uint64_t)1ULL), &r77);
            uint64_t t79 = r77;
            gm_l4 = t79;
        }
    }
gm_lb3:;
    {
        gm_b16_8 t80;
        GM_ST(void *, (uint8_t *)&t80, (void *)(gm_svqdrhms9i231));
        GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(6));
        gm_trqfvmjtt4sij t81 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t80, &t81);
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
inline __attribute__((aligned(4))) void gm_f_dump_effects_4fqcm0g(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_dump_effects_4fqcm0g F;
    gm_b16_8 gm_l0; /* effects */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 257u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_ccsq5cl((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t7;
    }
    gm_b16_8 t8 = gm_l0;
    gm_l2 = t8;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t14 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t12) + (uintptr_t)t14 * 96), 96);
                        }
                        {
                            void * t15 = (void *)((uint8_t *)&F.l1);
                            void * t16 = (void *)((uint8_t *)&F.l4);
                            gm_tvul7d1mdc2eq t17;
                            gm_f_dump_expr_l3bbdps((void *)&t17, (void *)NULL, cx, NULL, t16);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t18 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t15, &t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 253, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l3;
            uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)1ULL), &r20);
            uint64_t t22 = r20;
            gm_l3 = t22;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t23;
        GM_ST(void *, (uint8_t *)&t23, (void *)(gm_sgbumttiou4de));
        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(7));
        gm_trqfvmjtt4sij t24 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t23, &t24);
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
__attribute__((aligned(4))) void gm_f_dump_expr_l3bbdps(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_expr_l3bbdps F;
    void * gm_l0; /* e */
    void * gm_l2; /* l */
    gm_tj2m9dbh1ekv6 gm_l3; /* s */
    uint32_t gm_l4; /* n */
    uint32_t gm_l5; /* n */
    void * gm_l6; /* l */
    gm_t9qkh0rsooc8d gm_l8; /* s */
    gm_tibupt4dmcqai gm_l9; /* s */
    uint8_t gm_l10; /* b */
    gm_t08olq97rscn3 gm_l11; /* id */
    gm_t08olq97rscn3 gm_l12; /* id */
    void * gm_l13; /* x */
    void * gm_l14; /* x */
    gm_b16_8 gm_l15; /* elems */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l19; /* op */
    void * gm_l20; /* operand */
    gm_ts6oqppjh0ba3 gm_l21; /* op */
    void * gm_l22; /* lhs */
    void * gm_l23; /* rhs */
    gm_t08olq97rscn3 gm_l25; /* c */
    void * gm_l26; /* x */
    void * gm_l27; /* lhs */
    void * gm_l28; /* rhs */
    void * gm_l29; /* x */
    void * gm_l30; /* callee */
    gm_b16_8 gm_l31; /* args */
    uint8_t gm_l32; /* trailing_comma */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    void * gm_l36; /* base */
    void * gm_l37; /* index */
    gm_tao63pk3r18v5 gm_l38; /* x */
    void * gm_l39; /* lo */
    void * gm_l40; /* hi */
    void * gm_l41; /* base */
    gm_t08olq97rscn3 gm_l42; /* n */
    void * gm_l43; /* base */
    uint32_t gm_l44; /* index */
    void * gm_l45; /* x */
    uint8_t gm_l46; /* is_const */
    void * gm_l47; /* inner */
    uint8_t gm_l48; /* is_const */
    void * gm_l49; /* inner */
    uint8_t gm_l50; /* is_const */
    void * gm_l51; /* inner */
    gm_t3mf58gv9kf3n gm_l52; /* a */
    gm_tvul7d1mdc2eq gm_l53; /* length */
    void * gm_l54; /* l */
    void * gm_l55; /* err */
    void * gm_l56; /* ok */
    void * gm_l57; /* sig */
    void * gm_l58; /* x */
    void * gm_l59; /* s */
    void * gm_l60; /* u */
    void * gm_l61; /* eff */
    gm_b16_8 gm_l62; /* attrs */
    void * gm_l63; /* inner */
    void * gm_l64; /* f */
    void * gm_l65; /* h */
    gm_b16_8 gm_l66; /* <tmp> */
    uint64_t gm_l67; /* <tmp> */
    gm_tibupt4dmcqai gm_l69; /* s */
    void * gm_l70; /* f */
    gm_b16_8 gm_l71; /* <tmp> */
    uint64_t gm_l72; /* <tmp> */
    void * gm_l74; /* i */
    void * gm_l75; /* m */
    gm_b16_8 gm_l76; /* <tmp> */
    uint64_t gm_l77; /* <tmp> */
    void * gm_l79; /* w */
    gm_t08olq97rscn3 gm_l80; /* l */
    gm_b16_8 gm_l82; /* <tmp> */
    uint64_t gm_l83; /* <tmp> */
    uint64_t gm_l84; /* i */
    gm_b16_8 gm_l86; /* set */
    gm_b16_8 gm_l88; /* <tmp> */
    uint64_t gm_l89; /* <tmp> */
    void * gm_l91; /* x */
    void * gm_l92; /* f */
    gm_t08olq97rscn3 gm_l93; /* l */
    gm_b16_8 gm_l95; /* <tmp> */
    uint64_t gm_l96; /* <tmp> */
    void * gm_l99; /* x */
    gm_t08olq97rscn3 gm_l101; /* l */
    void * gm_l102; /* x */
    gm_t08olq97rscn3 gm_l103; /* l */
    gm_t3mf58gv9kf3n gm_l104; /* r */
    void * gm_l105; /* x */
    gm_b16_8 gm_l107; /* xs */
    gm_b16_8 gm_l109; /* <tmp> */
    uint64_t gm_l110; /* <tmp> */
    GM_STACK_CHECK(&F, 8561u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l112;
    gm_b16_8 gm_l113;
    gm_b16_8 gm_l114;
    gm_b16_8 gm_l115;
    gm_ta74l48cll4ro gm_l116;
    {
        gm_trqfvmjtt4sij t133;
        gm_f_list_ccsq5cl((void *)&t133, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t133;
        void * t134 = gm_l0;
        {
            {
                {
                    uint8_t t135 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t136 = (uint8_t)(t135 == ((uint8_t)0ULL));
                    if (!t136) {
                        goto gm_lb2;
                    }
                    void * t137 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l2 = t137;
                    {
                        void * t138 = (void *)((uint8_t *)&F.l1);
                        void * t139 = gm_l2;
                        gm_b16_8 t140 = gm_f_to_decimal_8bshn5b((void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)t139)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t141 = GM_LD(gm_b16_8, ((uint8_t *)&t140));
                        gm_tvul7d1mdc2eq t142;
                        GM_ST(uint8_t, (uint8_t *)&t142 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t142 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t142 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t142 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t142 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t142 + 8), t141);
                        gm_b0_1 t143 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t138, &t142);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            void * t144 = gm_l2;
                            uint8_t t145 = (uint8_t)(((((uint8_t *)t144) + 48))[8] != 0);
                            if (!t145) {
                                goto gm_lb4;
                            }
                            gm_tj2m9dbh1ekv6 t146 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)t144) + 48));
                            gm_l3 = t146;
                            void * t147 = (void *)((uint8_t *)&F.l1);
                            {
                                {
                                    uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                    uint8_t t149 = (uint8_t)(t148 == ((uint8_t)0ULL));
                                    if (!t149) {
                                        goto gm_lb6;
                                    }
                                    uint32_t t150 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 4));
                                    gm_l4 = t150;
                                    uint32_t t151 = gm_l4;
                                    gm_t88rcucg1b7uk t152;
                                    GM_ST(uint32_t, ((uint8_t *)&t152 + 0), t151);
                                    gm_b16_8 t153 = gm_f_format_s4n90cc((void *)NULL, cx, NULL, t152);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t154 = GM_LD(gm_b16_8, ((uint8_t *)&t153));
                                    gm_l113 = t154;
                                    goto gm_lb5;
                                }
gm_lb6:;
                                {
                                    uint8_t t155 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                    uint8_t t156 = (uint8_t)(t155 == ((uint8_t)1ULL));
                                    if (!t156) {
                                        goto gm_lb7;
                                    }
                                    uint32_t t157 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 4));
                                    gm_l5 = t157;
                                    uint32_t t158 = gm_l5;
                                    gm_t88rcucg1b7uk t159;
                                    GM_ST(uint32_t, ((uint8_t *)&t159 + 0), t158);
                                    gm_b16_8 t160 = gm_f_format_c0h6o29((void *)NULL, cx, NULL, t159);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t161 = GM_LD(gm_b16_8, ((uint8_t *)&t160));
                                    gm_l113 = t161;
                                    goto gm_lb5;
                                }
gm_lb7:;
                                {
                                    uint8_t t162 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                    uint8_t t163 = (uint8_t)(t162 == ((uint8_t)2ULL));
                                    if (!t163) {
                                        goto gm_lb8;
                                    }
                                    gm_b16_8 t164;
                                    GM_ST(void *, (uint8_t *)&t164, (void *)(gm_s6groq37ram3h));
                                    GM_ST(uintptr_t, (uint8_t *)&t164 + 8, (uintptr_t)(5));
                                    gm_l113 = t164;
                                    goto gm_lb5;
                                }
gm_lb8:;
                                {
                                    uint8_t t165 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                    uint8_t t166 = (uint8_t)(t165 == ((uint8_t)3ULL));
                                    if (!t166) {
                                        goto gm_lb9;
                                    }
                                    gm_b16_8 t167;
                                    GM_ST(void *, (uint8_t *)&t167, (void *)(gm_s0i3i86nphpsh));
                                    GM_ST(uintptr_t, (uint8_t *)&t167 + 8, (uintptr_t)(5));
                                    gm_l113 = t167;
                                    goto gm_lb5;
                                }
gm_lb9:;
                                gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 350, 30);
                            }
gm_lb5:;
                            gm_b16_8 t168 = gm_l113;
                            gm_tvul7d1mdc2eq t169;
                            GM_ST(uint8_t, (uint8_t *)&t169 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t169 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t169 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t169 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t169 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_b16_8, ((uint8_t *)&t169 + 8), t168);
                            gm_b0_1 t170 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t147, &t169);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                    }
gm_lb3:;
                    void * t171 = gm_l2;
                    uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)t171) + 60));
                    if (t172) {
                        gm_b16_8 t173;
                        GM_ST(void *, (uint8_t *)&t173, (void *)(gm_ssbg0bg772d67));
                        GM_ST(uintptr_t, (uint8_t *)&t173 + 8, (uintptr_t)(4));
                        gm_l114 = t173;
                    } else {
                        gm_b16_8 t174;
                        GM_ST(void *, (uint8_t *)&t174, (void *)(gm_sjkj5g78lejrj));
                        GM_ST(uintptr_t, (uint8_t *)&t174 + 8, (uintptr_t)(3));
                        gm_l114 = t174;
                    }
                    {
                        gm_b16_8 t175 = gm_l114;
                        gm_trqfvmjtt4sij t176 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t175, &t176);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb2:;
            }
            {
                {
                    uint8_t t177 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t178 = (uint8_t)(t177 == ((uint8_t)1ULL));
                    if (!t178) {
                        goto gm_lb10;
                    }
                    void * t179 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l6 = t179;
                    {
                        gm_trqfvmjtt4sij t180;
                        gm_f_list_uvfu1k1((void *)&t180, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l7 = t180;
                    }
                    {
                        void * t181 = gm_l6;
                        void * t182 = (void *)((uint8_t *)&F.l7);
                        gm_b0_1 t183 = gm_f_write_v26t591((void *)NULL, cx, NULL, &(*(gm_tngtuiuskn938 *)((uint8_t *)t181)), t182);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t184 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                        gm_b16_8 t186 = GM_LD(gm_b16_8, ((uint8_t *)&t185));
                        gm_tvul7d1mdc2eq t187;
                        GM_ST(uint8_t, (uint8_t *)&t187 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t187 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t187 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t187 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t187 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t187 + 8), t186);
                        gm_b0_1 t188 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t184, &t187);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            void * t189 = gm_l6;
                            uint8_t t190 = (uint8_t)(((((uint8_t *)t189) + 96))[1] != 0);
                            if (!t190) {
                                goto gm_lb12;
                            }
                            gm_t9qkh0rsooc8d t191 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t189) + 96));
                            gm_l8 = t191;
                            void * t192 = (void *)((uint8_t *)&F.l1);
                            gm_t9qkh0rsooc8d t193 = gm_l8;
                            gm_b16_8 t194 = gm_f_float_suffix_7g3bh9c(t193);
                            gm_tvul7d1mdc2eq t195;
                            GM_ST(uint8_t, (uint8_t *)&t195 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t195 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t195 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t195 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t195 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_b16_8, ((uint8_t *)&t195 + 8), t194);
                            gm_b0_1 t196 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t192, &t195);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                    }
gm_lb11:;
                    {
                        gm_b16_8 t197;
                        GM_ST(void *, (uint8_t *)&t197, (void *)(gm_s4cess8gum6i7));
                        GM_ST(uintptr_t, (uint8_t *)&t197 + 8, (uintptr_t)(5));
                        gm_trqfvmjtt4sij t198 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t197, &t198);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb10:;
                {
                    uint8_t t199 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t200 = (uint8_t)(t199 == ((uint8_t)2ULL));
                    if (!t200) {
                        goto gm_lb13;
                    }
                    {
                        memmove(((uint8_t *)&gm_l9), ((((uint8_t *)t134) + 8) + 8), 24);
                    }
                    {
                        gm_tibupt4dmcqai t201 = GM_LD(gm_tibupt4dmcqai, ((uint8_t *)&gm_l9));
                        gm_f_str_lit_a2k13t3((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, &t201);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb13:;
                {
                    uint8_t t202 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t203 = (uint8_t)(t202 == ((uint8_t)3ULL));
                    if (!t203) {
                        goto gm_lb14;
                    }
                    uint8_t t204 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 8));
                    gm_l10 = t204;
                    {
                        gm_b16_8 t205;
                        GM_ST(void *, (uint8_t *)&t205, (void *)(gm_s929lennfd3g6));
                        GM_ST(uintptr_t, (uint8_t *)&t205 + 8, (uintptr_t)(4));
                        uint8_t t206 = gm_l10;
                        if (t206) {
                            gm_b16_8 t207;
                            GM_ST(void *, (uint8_t *)&t207, (void *)(gm_sehko5bb96s6p));
                            GM_ST(uintptr_t, (uint8_t *)&t207 + 8, (uintptr_t)(4));
                            gm_l115 = t207;
                        } else {
                            gm_b16_8 t208;
                            GM_ST(void *, (uint8_t *)&t208, (void *)(gm_sogehh8t1m7tn));
                            GM_ST(uintptr_t, (uint8_t *)&t208 + 8, (uintptr_t)(5));
                            gm_l115 = t208;
                        }
                        gm_b16_8 t209 = gm_l115;
                        gm_tvul7d1mdc2eq t210;
                        GM_ST(uint8_t, (uint8_t *)&t210 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t210 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t210 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t210 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t210 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t210 + 8), t209);
                        gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t205, &t210);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb14:;
                {
                    uint8_t t211 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t212 = (uint8_t)(t211 == ((uint8_t)4ULL));
                    if (!t212) {
                        goto gm_lb15;
                    }
                    gm_b16_8 t213;
                    GM_ST(void *, (uint8_t *)&t213, (void *)(gm_squedv51820an));
                    GM_ST(uintptr_t, (uint8_t *)&t213 + 8, (uintptr_t)(4));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 0), ((uint8_t)0ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 8), t213);
                    goto gm_fdone;
                }
gm_lb15:;
                {
                    uint8_t t214 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t215 = (uint8_t)(t214 == ((uint8_t)5ULL));
                    if (!t215) {
                        goto gm_lb16;
                    }
                    gm_b16_8 t216;
                    GM_ST(void *, (uint8_t *)&t216, (void *)(gm_sr899mamktpvo));
                    GM_ST(uintptr_t, (uint8_t *)&t216 + 8, (uintptr_t)(6));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 0), ((uint8_t)0ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 8), t216);
                    goto gm_fdone;
                }
gm_lb16:;
            }
            {
                {
                    uint8_t t217 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t218 = (uint8_t)(t217 == ((uint8_t)6ULL));
                    if (!t218) {
                        goto gm_lb17;
                    }
                    {
                        memmove(((uint8_t *)&gm_l11), ((((uint8_t *)t134) + 8) + 8), 32);
                    }
                    {
                        gm_b16_8 t219;
                        GM_ST(void *, (uint8_t *)&t219, (void *)(gm_sup2jn5hml593));
                        GM_ST(uintptr_t, (uint8_t *)&t219 + 8, (uintptr_t)(5));
                        gm_tvul7d1mdc2eq t220;
                        gm_f_ident_sx_kd0v352((void *)&t220, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l11)));
                        gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t219, &t220);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb17:;
                {
                    uint8_t t221 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t222 = (uint8_t)(t221 == ((uint8_t)7ULL));
                    if (!t222) {
                        goto gm_lb18;
                    }
                    gm_b16_8 t223;
                    GM_ST(void *, (uint8_t *)&t223, (void *)(gm_snftglmif3ta2));
                    GM_ST(uintptr_t, (uint8_t *)&t223 + 8, (uintptr_t)(10));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 0), ((uint8_t)0ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 8), t223);
                    goto gm_fdone;
                }
gm_lb18:;
                {
                    uint8_t t224 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t225 = (uint8_t)(t224 == ((uint8_t)8ULL));
                    if (!t225) {
                        goto gm_lb19;
                    }
                    {
                        memmove(((uint8_t *)&gm_l12), ((((uint8_t *)t134) + 8) + 8), 32);
                    }
                    {
                        gm_b16_8 t226;
                        GM_ST(void *, (uint8_t *)&t226, (void *)(gm_sg1h22ve4uqmq));
                        GM_ST(uintptr_t, (uint8_t *)&t226 + 8, (uintptr_t)(3));
                        gm_tvul7d1mdc2eq t227;
                        gm_f_ident_sx_kd0v352((void *)&t227, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l12)));
                        gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t226, &t227);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb19:;
                {
                    uint8_t t228 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t229 = (uint8_t)(t228 == ((uint8_t)9ULL));
                    if (!t229) {
                        goto gm_lb20;
                    }
                    void * t230 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l13 = t230;
                    {
                        gm_b16_8 t231;
                        GM_ST(void *, (uint8_t *)&t231, (void *)(gm_s7s32h358ordg));
                        GM_ST(uintptr_t, (uint8_t *)&t231 + 8, (uintptr_t)(5));
                        void * t232 = gm_l13;
                        gm_tvul7d1mdc2eq t233;
                        gm_f_dump_expr_l3bbdps((void *)&t233, (void *)NULL, cx, NULL, t232);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t231, &t233);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb20:;
                {
                    uint8_t t234 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t235 = (uint8_t)(t234 == ((uint8_t)11ULL));
                    if (!t235) {
                        goto gm_lb21;
                    }
                    void * t236 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l14 = t236;
                    {
                        gm_b16_8 t237;
                        GM_ST(void *, (uint8_t *)&t237, (void *)(gm_s2f5ea3l0ep8h));
                        GM_ST(uintptr_t, (uint8_t *)&t237 + 8, (uintptr_t)(8));
                        void * t238 = gm_l14;
                        gm_tvul7d1mdc2eq t239;
                        gm_f_dump_expr_l3bbdps((void *)&t239, (void *)NULL, cx, NULL, t238);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t237, &t239);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb21:;
                {
                    uint8_t t240 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t241 = (uint8_t)(t240 == ((uint8_t)10ULL));
                    if (!t241) {
                        goto gm_lb22;
                    }
                    gm_b16_8 t242 = GM_LD(gm_b16_8, ((((uint8_t *)t134) + 8) + 8));
                    gm_l15 = t242;
                    gm_b16_8 t243 = gm_l15;
                    gm_l16 = t243;
                    gm_l17 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t244 = gm_l17;
                            uint64_t t245 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint8_t t246 = (t244 < t245);
                            if (!t246) {
                                goto gm_lb23;
                            }
                            {
                                void * t247 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                uint64_t t249 = gm_l17;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l18), (((uint8_t *)t247) + (uintptr_t)t249 * 144), 144);
                                        }
                                        {
                                            void * t250 = (void *)((uint8_t *)&F.l1);
                                            void * t251 = (void *)((uint8_t *)&F.l18);
                                            gm_tvul7d1mdc2eq t252;
                                            gm_f_dump_tuple_elem_bul8rgi((void *)&t252, (void *)NULL, cx, NULL, t251);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t253 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t250, &t252);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb26;
                                    }
gm_lb27:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 376, 13);
                                }
gm_lb26:;
                            }
gm_lb25:;
                            uint64_t t254 = gm_l17;
                            uint64_t r255; bool o256 = __builtin_add_overflow(t254, ((uint64_t)1ULL), &r255);
                            uint64_t t257 = r255;
                            gm_l17 = t257;
                        }
                    }
gm_lb23:;
                    {
                        gm_b16_8 t258;
                        GM_ST(void *, (uint8_t *)&t258, (void *)(gm_sk83con0mdsfe));
                        GM_ST(uintptr_t, (uint8_t *)&t258 + 8, (uintptr_t)(5));
                        gm_trqfvmjtt4sij t259 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t258, &t259);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb22:;
            }
            {
                {
                    uint8_t t260 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t261 = (uint8_t)(t260 == ((uint8_t)12ULL));
                    if (!t261) {
                        goto gm_lb28;
                    }
                    gm_t9qkh0rsooc8d t262 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t134) + 8) + 8));
                    gm_l19 = t262;
                    void * t263 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l20 = t263;
                    {
                        gm_b16_8 t264;
                        GM_ST(void *, (uint8_t *)&t264, (void *)(gm_sbiv3c5qa6ipi));
                        GM_ST(uintptr_t, (uint8_t *)&t264 + 8, (uintptr_t)(5));
                        gm_t9qkh0rsooc8d t265 = gm_l19;
                        gm_b16_8 t266 = gm_f_unop_name_j99tcv9(t265);
                        void * t267 = gm_l20;
                        gm_tvul7d1mdc2eq t268;
                        GM_ST(uint8_t, (uint8_t *)&t268 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t268 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t268 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t268 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t268 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t268 + 8), t266);
                        gm_tvul7d1mdc2eq t269;
                        gm_f_dump_expr_l3bbdps((void *)&t269, (void *)NULL, cx, NULL, t267);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node2_b4qpqat((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t264, &t268, &t269);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb28:;
                {
                    uint8_t t270 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t271 = (uint8_t)(t270 == ((uint8_t)13ULL));
                    if (!t271) {
                        goto gm_lb29;
                    }
                    gm_ts6oqppjh0ba3 t272 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t134) + 8) + 8));
                    gm_l21 = t272;
                    void * t273 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l22 = t273;
                    void * t274 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 16));
                    gm_l23 = t274;
                    {
                        void * t275 = (void *)((uint8_t *)&F.l1);
                        gm_ts6oqppjh0ba3 t276 = gm_l21;
                        gm_b16_8 t277 = gm_f_binop_name_1d6k17q(t276);
                        gm_tvul7d1mdc2eq t278;
                        GM_ST(uint8_t, (uint8_t *)&t278 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t278 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t278 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t278 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t278 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t278 + 8), t277);
                        gm_b0_1 t279 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t275, &t278);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t280 = (void *)((uint8_t *)&F.l1);
                        void * t281 = gm_l22;
                        gm_tvul7d1mdc2eq t282;
                        gm_f_dump_expr_l3bbdps((void *)&t282, (void *)NULL, cx, NULL, t281);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t283 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t280, &t282);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t284 = (void *)((uint8_t *)&F.l1);
                        void * t285 = gm_l23;
                        gm_tvul7d1mdc2eq t286;
                        gm_f_dump_expr_l3bbdps((void *)&t286, (void *)NULL, cx, NULL, t285);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t287 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t284, &t286);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t288;
                        GM_ST(void *, (uint8_t *)&t288, (void *)(gm_s8e72gdumihb1));
                        GM_ST(uintptr_t, (uint8_t *)&t288 + 8, (uintptr_t)(6));
                        gm_trqfvmjtt4sij t289 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t288, &t289);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb29:;
                {
                    uint8_t t290 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t291 = (uint8_t)(t290 == ((uint8_t)14ULL));
                    if (!t291) {
                        goto gm_lb30;
                    }
                    {
                        memmove(((uint8_t *)&F.l24), ((((uint8_t *)t134) + 8) + 8), 64);
                    }
                    {
                        void * t292 = (void *)((uint8_t *)&F.l1);
                        void * t293 = GM_LD(void *, ((uint8_t *)&F.l24));
                        gm_tvul7d1mdc2eq t294;
                        gm_f_dump_expr_l3bbdps((void *)&t294, (void *)NULL, cx, NULL, t293);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t295 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t292, &t294);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t296 = (uint8_t)(((((uint8_t *)&F.l24) + 8))[32] != 0);
                            if (!t296) {
                                goto gm_lb32;
                            }
                            {
                                memmove(((uint8_t *)&gm_l25), (((uint8_t *)&F.l24) + 8), 32);
                            }
                            {
                                void * t297 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t298;
                                GM_ST(void *, (uint8_t *)&t298, (void *)(gm_sqrfl54mgc34i));
                                GM_ST(uintptr_t, (uint8_t *)&t298 + 8, (uintptr_t)(7));
                                gm_tvul7d1mdc2eq t299;
                                gm_f_ident_sx_kd0v352((void *)&t299, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l25)));
                                gm_tvul7d1mdc2eq t300;
                                gm_f_node1_gpsjtpc((void *)&t300, (void *)NULL, cx, NULL, t298, &t299);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t301 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t297, &t300);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb31;
                        }
gm_lb32:;
                    }
gm_lb31:;
                    {
                        void * t302 = (void *)((uint8_t *)&F.l1);
                        void * t303 = GM_LD(void *, (((uint8_t *)&F.l24) + 48));
                        gm_tvul7d1mdc2eq t304;
                        gm_f_dump_expr_l3bbdps((void *)&t304, (void *)NULL, cx, NULL, t303);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t305 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t302, &t304);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t306;
                        GM_ST(void *, (uint8_t *)&t306, (void *)(gm_s9es2tos1bhfp));
                        GM_ST(uintptr_t, (uint8_t *)&t306 + 8, (uintptr_t)(4));
                        gm_trqfvmjtt4sij t307 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t306, &t307);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb30:;
            }
            {
                {
                    uint8_t t308 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t309 = (uint8_t)(t308 == ((uint8_t)15ULL));
                    if (!t309) {
                        goto gm_lb33;
                    }
                    void * t310 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l26 = t310;
                    {
                        gm_b16_8 t311;
                        GM_ST(void *, (uint8_t *)&t311, (void *)(gm_s0mm4r75od12l));
                        GM_ST(uintptr_t, (uint8_t *)&t311 + 8, (uintptr_t)(6));
                        void * t312 = gm_l26;
                        gm_tvul7d1mdc2eq t313;
                        gm_f_dump_expr_l3bbdps((void *)&t313, (void *)NULL, cx, NULL, t312);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t311, &t313);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb33:;
                {
                    uint8_t t314 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t315 = (uint8_t)(t314 == ((uint8_t)16ULL));
                    if (!t315) {
                        goto gm_lb34;
                    }
                    void * t316 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l27 = t316;
                    void * t317 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l28 = t317;
                    {
                        gm_b16_8 t318;
                        GM_ST(void *, (uint8_t *)&t318, (void *)(gm_s79a8ngj68lbf));
                        GM_ST(uintptr_t, (uint8_t *)&t318 + 8, (uintptr_t)(4));
                        void * t319 = gm_l27;
                        gm_tvul7d1mdc2eq t320;
                        gm_f_dump_expr_l3bbdps((void *)&t320, (void *)NULL, cx, NULL, t319);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t321 = gm_l28;
                        gm_tvul7d1mdc2eq t322;
                        gm_f_dump_expr_l3bbdps((void *)&t322, (void *)NULL, cx, NULL, t321);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node2_b4qpqat((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t318, &t320, &t322);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb34:;
                {
                    uint8_t t323 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t324 = (uint8_t)(t323 == ((uint8_t)17ULL));
                    if (!t324) {
                        goto gm_lb35;
                    }
                    void * t325 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l29 = t325;
                    {
                        gm_b16_8 t326;
                        GM_ST(void *, (uint8_t *)&t326, (void *)(gm_sh4niqnmh73co));
                        GM_ST(uintptr_t, (uint8_t *)&t326 + 8, (uintptr_t)(5));
                        void * t327 = gm_l29;
                        gm_tvul7d1mdc2eq t328;
                        gm_f_dump_expr_l3bbdps((void *)&t328, (void *)NULL, cx, NULL, t327);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t326, &t328);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb35:;
                {
                    uint8_t t329 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t330 = (uint8_t)(t329 == ((uint8_t)18ULL));
                    if (!t330) {
                        goto gm_lb36;
                    }
                    void * t331 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l30 = t331;
                    gm_b16_8 t332 = GM_LD(gm_b16_8, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l31 = t332;
                    uint8_t t333 = GM_LD(uint8_t, (((((uint8_t *)t134) + 8) + 8) + 24));
                    gm_l32 = t333;
                    {
                        void * t334 = (void *)((uint8_t *)&F.l1);
                        void * t335 = gm_l30;
                        gm_tvul7d1mdc2eq t336;
                        gm_f_dump_expr_l3bbdps((void *)&t336, (void *)NULL, cx, NULL, t335);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t337 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t334, &t336);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_b16_8 t338 = gm_l31;
                    gm_l33 = t338;
                    gm_l34 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t339 = gm_l34;
                            uint64_t t340 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                            uint8_t t341 = (t339 < t340);
                            if (!t341) {
                                goto gm_lb37;
                            }
                            {
                                void * t342 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                uint64_t t343 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                uint64_t t344 = gm_l34;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l35), (((uint8_t *)t342) + (uintptr_t)t344 * 152), 152);
                                        }
                                        {
                                            void * t345 = (void *)((uint8_t *)&F.l1);
                                            void * t346 = (void *)((uint8_t *)&F.l35);
                                            gm_tvul7d1mdc2eq t347;
                                            gm_f_dump_arg_9iv8pdv((void *)&t347, (void *)NULL, cx, NULL, t346);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t348 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t345, &t347);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb40;
                                    }
gm_lb41:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 397, 13);
                                }
gm_lb40:;
                            }
gm_lb39:;
                            uint64_t t349 = gm_l34;
                            uint64_t r350; bool o351 = __builtin_add_overflow(t349, ((uint64_t)1ULL), &r350);
                            uint64_t t352 = r350;
                            gm_l34 = t352;
                        }
                    }
gm_lb37:;
                    uint8_t t353 = gm_l32;
                    if (t353) {
                        void * t354 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t355;
                        GM_ST(void *, (uint8_t *)&t355, (void *)(gm_srq9bjb7d7qo7));
                        GM_ST(uintptr_t, (uint8_t *)&t355 + 8, (uintptr_t)(14));
                        gm_tvul7d1mdc2eq t356;
                        GM_ST(uint8_t, (uint8_t *)&t356 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t356 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t356 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t356 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t356 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t356 + 8), t355);
                        gm_b0_1 t357 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t354, &t356);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t358;
                        GM_ST(void *, (uint8_t *)&t358, (void *)(gm_spbv5h8c0ukao));
                        GM_ST(uintptr_t, (uint8_t *)&t358 + 8, (uintptr_t)(4));
                        gm_trqfvmjtt4sij t359 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t358, &t359);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb36:;
            }
            {
                {
                    uint8_t t360 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t361 = (uint8_t)(t360 == ((uint8_t)19ULL));
                    if (!t361) {
                        goto gm_lb42;
                    }
                    void * t362 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l36 = t362;
                    void * t363 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l37 = t363;
                    {
                        gm_b16_8 t364;
                        GM_ST(void *, (uint8_t *)&t364, (void *)(gm_s5dbqnns2epkg));
                        GM_ST(uintptr_t, (uint8_t *)&t364 + 8, (uintptr_t)(5));
                        void * t365 = gm_l36;
                        gm_tvul7d1mdc2eq t366;
                        gm_f_dump_expr_l3bbdps((void *)&t366, (void *)NULL, cx, NULL, t365);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t367 = gm_l37;
                        gm_tvul7d1mdc2eq t368;
                        gm_f_dump_expr_l3bbdps((void *)&t368, (void *)NULL, cx, NULL, t367);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node2_b4qpqat((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t364, &t366, &t368);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb42:;
                {
                    uint8_t t369 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t370 = (uint8_t)(t369 == ((uint8_t)20ULL));
                    if (!t370) {
                        goto gm_lb43;
                    }
                    {
                        memmove(((uint8_t *)&gm_l38), ((((uint8_t *)t134) + 8) + 8), 32);
                    }
                    {
                        void * t371 = (void *)((uint8_t *)&F.l1);
                        void * t372 = GM_LD(void *, ((uint8_t *)&gm_l38));
                        gm_tvul7d1mdc2eq t373;
                        gm_f_dump_expr_l3bbdps((void *)&t373, (void *)NULL, cx, NULL, t372);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t374 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t371, &t373);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t375 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l38) + 8)) != 0);
                            if (!t375) {
                                goto gm_lb45;
                            }
                            void * t376 = GM_LD(void *, (((uint8_t *)&gm_l38) + 8));
                            gm_l39 = t376;
                            {
                                void * t377 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t378;
                                GM_ST(void *, (uint8_t *)&t378, (void *)(gm_s3bakerohlr2a));
                                GM_ST(uintptr_t, (uint8_t *)&t378 + 8, (uintptr_t)(2));
                                void * t379 = gm_l39;
                                gm_tvul7d1mdc2eq t380;
                                gm_f_dump_expr_l3bbdps((void *)&t380, (void *)NULL, cx, NULL, t379);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tvul7d1mdc2eq t381;
                                gm_f_node1_gpsjtpc((void *)&t381, (void *)NULL, cx, NULL, t378, &t380);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t382 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t377, &t381);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb44;
                        }
gm_lb45:;
                    }
gm_lb44:;
                    {
                        {
                            uint8_t t383 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l38) + 16)) != 0);
                            if (!t383) {
                                goto gm_lb47;
                            }
                            void * t384 = GM_LD(void *, (((uint8_t *)&gm_l38) + 16));
                            gm_l40 = t384;
                            {
                                void * t385 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t386;
                                GM_ST(void *, (uint8_t *)&t386, (void *)(gm_samlp70hmirme));
                                GM_ST(uintptr_t, (uint8_t *)&t386 + 8, (uintptr_t)(2));
                                void * t387 = gm_l40;
                                gm_tvul7d1mdc2eq t388;
                                gm_f_dump_expr_l3bbdps((void *)&t388, (void *)NULL, cx, NULL, t387);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tvul7d1mdc2eq t389;
                                gm_f_node1_gpsjtpc((void *)&t389, (void *)NULL, cx, NULL, t386, &t388);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t390 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t385, &t389);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb46;
                        }
gm_lb47:;
                    }
gm_lb46:;
                    uint8_t t391 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 24));
                    if (t391) {
                        void * t392 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t393;
                        GM_ST(void *, (uint8_t *)&t393, (void *)(gm_s3ia9jm7npe6t));
                        GM_ST(uintptr_t, (uint8_t *)&t393 + 8, (uintptr_t)(9));
                        gm_tvul7d1mdc2eq t394;
                        GM_ST(uint8_t, (uint8_t *)&t394 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t394 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t394 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t394 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t394 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t394 + 8), t393);
                        gm_b0_1 t395 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t392, &t394);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t396;
                        GM_ST(void *, (uint8_t *)&t396, (void *)(gm_ss496b65r9omj));
                        GM_ST(uintptr_t, (uint8_t *)&t396 + 8, (uintptr_t)(5));
                        gm_trqfvmjtt4sij t397 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t396, &t397);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb43:;
            }
            {
                {
                    uint8_t t398 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t399 = (uint8_t)(t398 == ((uint8_t)21ULL));
                    if (!t399) {
                        goto gm_lb48;
                    }
                    void * t400 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l41 = t400;
                    {
                        memmove(((uint8_t *)&gm_l42), (((((uint8_t *)t134) + 8) + 8) + 8), 32);
                    }
                    {
                        gm_b16_8 t401;
                        GM_ST(void *, (uint8_t *)&t401, (void *)(gm_s1jboc8lkvac0));
                        GM_ST(uintptr_t, (uint8_t *)&t401 + 8, (uintptr_t)(5));
                        void * t402 = gm_l41;
                        gm_tvul7d1mdc2eq t403;
                        gm_f_dump_expr_l3bbdps((void *)&t403, (void *)NULL, cx, NULL, t402);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tvul7d1mdc2eq t404;
                        gm_f_ident_sx_kd0v352((void *)&t404, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l42)));
                        gm_f_node2_b4qpqat((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t401, &t403, &t404);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb48:;
                {
                    uint8_t t405 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t406 = (uint8_t)(t405 == ((uint8_t)22ULL));
                    if (!t406) {
                        goto gm_lb49;
                    }
                    void * t407 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l43 = t407;
                    uint32_t t408 = GM_LD(uint32_t, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l44 = t408;
                    {
                        gm_b16_8 t409;
                        GM_ST(void *, (uint8_t *)&t409, (void *)(gm_s7ntlu0vonte9));
                        GM_ST(uintptr_t, (uint8_t *)&t409 + 8, (uintptr_t)(11));
                        void * t410 = gm_l43;
                        gm_tvul7d1mdc2eq t411;
                        gm_f_dump_expr_l3bbdps((void *)&t411, (void *)NULL, cx, NULL, t410);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t412 = gm_l44;
                        gm_t88rcucg1b7uk t413;
                        GM_ST(uint32_t, ((uint8_t *)&t413 + 0), t412);
                        gm_b16_8 t414 = gm_f_format_32n178h((void *)NULL, cx, NULL, t413);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t415 = GM_LD(gm_b16_8, ((uint8_t *)&t414));
                        gm_tvul7d1mdc2eq t416;
                        GM_ST(uint8_t, (uint8_t *)&t416 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t416 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t416 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t416 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t416 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t416 + 8), t415);
                        gm_f_node2_b4qpqat((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t409, &t411, &t416);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb49:;
                {
                    uint8_t t417 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t418 = (uint8_t)(t417 == ((uint8_t)23ULL));
                    if (!t418) {
                        goto gm_lb50;
                    }
                    void * t419 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l45 = t419;
                    {
                        gm_b16_8 t420;
                        GM_ST(void *, (uint8_t *)&t420, (void *)(gm_s8aj3oag1l1u0));
                        GM_ST(uintptr_t, (uint8_t *)&t420 + 8, (uintptr_t)(13));
                        void * t421 = gm_l45;
                        gm_tvul7d1mdc2eq t422;
                        gm_f_dump_expr_l3bbdps((void *)&t422, (void *)NULL, cx, NULL, t421);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t420, &t422);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb50:;
                {
                    uint8_t t423 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t424 = (uint8_t)(t423 == ((uint8_t)24ULL));
                    if (!t424) {
                        goto gm_lb51;
                    }
                    uint8_t t425 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 8));
                    gm_l46 = t425;
                    void * t426 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l47 = t426;
                    gm_b16_8 t427;
                    GM_ST(void *, (uint8_t *)&t427, (void *)(gm_svvuql4te1jp4));
                    GM_ST(uintptr_t, (uint8_t *)&t427 + 8, (uintptr_t)(8));
                    uint8_t t428 = gm_l46;
                    void * t429 = gm_l47;
                    gm_f_const_type_o8v21gi((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t427, t428, t429);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb51:;
                {
                    uint8_t t430 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t431 = (uint8_t)(t430 == ((uint8_t)25ULL));
                    if (!t431) {
                        goto gm_lb52;
                    }
                    uint8_t t432 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 8));
                    gm_l48 = t432;
                    void * t433 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l49 = t433;
                    gm_b16_8 t434;
                    GM_ST(void *, (uint8_t *)&t434, (void *)(gm_s0gu0jo9fq1ca));
                    GM_ST(uintptr_t, (uint8_t *)&t434 + 8, (uintptr_t)(10));
                    uint8_t t435 = gm_l48;
                    void * t436 = gm_l49;
                    gm_f_const_type_o8v21gi((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t434, t435, t436);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb52:;
            }
            {
                {
                    uint8_t t437 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t438 = (uint8_t)(t437 == ((uint8_t)26ULL));
                    if (!t438) {
                        goto gm_lb53;
                    }
                    uint8_t t439 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 8));
                    gm_l50 = t439;
                    void * t440 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l51 = t440;
                    gm_b16_8 t441;
                    GM_ST(void *, (uint8_t *)&t441, (void *)(gm_sgf1euukkdve3));
                    GM_ST(uintptr_t, (uint8_t *)&t441 + 8, (uintptr_t)(13));
                    uint8_t t442 = gm_l50;
                    void * t443 = gm_l51;
                    gm_f_const_type_o8v21gi((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t441, t442, t443);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb53:;
                {
                    uint8_t t444 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t445 = (uint8_t)(t444 == ((uint8_t)27ULL));
                    if (!t445) {
                        goto gm_lb54;
                    }
                    gm_t3mf58gv9kf3n t446 = GM_LD(gm_t3mf58gv9kf3n, ((((uint8_t *)t134) + 8) + 8));
                    gm_l52 = t446;
                    {
                        gm_b16_8 t447;
                        GM_ST(void *, (uint8_t *)&t447, (void *)(gm_sfdbfrv46lihd));
                        GM_ST(uintptr_t, (uint8_t *)&t447 + 8, (uintptr_t)(1));
                        GM_ST(uint8_t, (uint8_t *)&gm_l53 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l53 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l53 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l53 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l53 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l53 + 8), t447);
                    }
                    {
                        {
                            uint8_t t448 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l52)) != 0);
                            if (!t448) {
                                goto gm_lb56;
                            }
                            void * t449 = GM_LD(void *, ((uint8_t *)&gm_l52));
                            gm_l54 = t449;
                            void * t450 = gm_l54;
                            gm_f_dump_expr_l3bbdps((void *)&gm_l53, (void *)NULL, cx, NULL, t450);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb55;
                        }
gm_lb56:;
                    }
gm_lb55:;
                    {
                        gm_b16_8 t451;
                        GM_ST(void *, (uint8_t *)&t451, (void *)(gm_smedhknhdrf46));
                        GM_ST(uintptr_t, (uint8_t *)&t451 + 8, (uintptr_t)(10));
                        void * t452 = GM_LD(void *, (((uint8_t *)&gm_l52) + 8));
                        gm_tvul7d1mdc2eq t453 = GM_LD(gm_tvul7d1mdc2eq, ((uint8_t *)&gm_l53));
                        gm_tvul7d1mdc2eq t454;
                        gm_f_dump_expr_l3bbdps((void *)&t454, (void *)NULL, cx, NULL, t452);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node2_b4qpqat((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t451, &t453, &t454);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb54:;
                {
                    uint8_t t455 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t456 = (uint8_t)(t455 == ((uint8_t)28ULL));
                    if (!t456) {
                        goto gm_lb57;
                    }
                    void * t457 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l55 = t457;
                    void * t458 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l56 = t458;
                    {
                        gm_b16_8 t459;
                        GM_ST(void *, (uint8_t *)&t459, (void *)(gm_s3r7cg0hbrkdg));
                        GM_ST(uintptr_t, (uint8_t *)&t459 + 8, (uintptr_t)(16));
                        void * t460 = gm_l55;
                        gm_tvul7d1mdc2eq t461;
                        gm_f_dump_expr_l3bbdps((void *)&t461, (void *)NULL, cx, NULL, t460);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t462 = gm_l56;
                        gm_tvul7d1mdc2eq t463;
                        gm_f_dump_expr_l3bbdps((void *)&t463, (void *)NULL, cx, NULL, t462);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node2_b4qpqat((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t459, &t461, &t463);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb57:;
                {
                    uint8_t t464 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t465 = (uint8_t)(t464 == ((uint8_t)29ULL));
                    if (!t465) {
                        goto gm_lb58;
                    }
                    void * t466 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l57 = t466;
                    {
                        gm_b16_8 t467;
                        GM_ST(void *, (uint8_t *)&t467, (void *)(gm_s252dj7ek002d));
                        GM_ST(uintptr_t, (uint8_t *)&t467 + 8, (uintptr_t)(7));
                        void * t468 = gm_l57;
                        gm_trqfvmjtt4sij t469;
                        gm_f_list_ccsq5cl((void *)&t469, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_dump_fn_sig_4ip3qer((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t467, t468, &t469);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb58:;
            }
            {
                {
                    uint8_t t470 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t471 = (uint8_t)(t470 == ((uint8_t)30ULL));
                    if (!t471) {
                        goto gm_lb59;
                    }
                    void * t472 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l58 = t472;
                    {
                        gm_b16_8 t473;
                        GM_ST(void *, (uint8_t *)&t473, (void *)(gm_sa26g0ksgdkma));
                        GM_ST(uintptr_t, (uint8_t *)&t473 + 8, (uintptr_t)(9));
                        void * t474 = gm_l58;
                        gm_tvul7d1mdc2eq t475;
                        gm_f_dump_expr_l3bbdps((void *)&t475, (void *)NULL, cx, NULL, t474);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t473, &t475);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb59:;
                {
                    uint8_t t476 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t477 = (uint8_t)(t476 == ((uint8_t)31ULL));
                    if (!t477) {
                        goto gm_lb60;
                    }
                    void * t478 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l59 = t478;
                    void * t479 = gm_l59;
                    gm_f_dump_struct_lit_n9dqlnm((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t479);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb60:;
                {
                    uint8_t t480 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t481 = (uint8_t)(t480 == ((uint8_t)32ULL));
                    if (!t481) {
                        goto gm_lb61;
                    }
                    void * t482 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l60 = t482;
                    void * t483 = gm_l60;
                    gm_f_dump_union_lit_leu6qp2((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t483);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb61:;
                {
                    uint8_t t484 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t485 = (uint8_t)(t484 == ((uint8_t)33ULL));
                    if (!t485) {
                        goto gm_lb62;
                    }
                    void * t486 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l61 = t486;
                    void * t487 = gm_l61;
                    gm_f_dump_effect_lit_4vqnm1n((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t487);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb62:;
                {
                    uint8_t t488 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t489 = (uint8_t)(t488 == ((uint8_t)34ULL));
                    if (!t489) {
                        goto gm_lb63;
                    }
                    gm_b16_8 t490 = GM_LD(gm_b16_8, ((((uint8_t *)t134) + 8) + 8));
                    gm_l62 = t490;
                    void * t491 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 16));
                    gm_l63 = t491;
                    void * t492 = (void *)((uint8_t *)&F.l1);
                    gm_b16_8 t493 = gm_l62;
                    gm_b16_8 t494 = GM_LD(gm_b16_8, ((uint8_t *)&t493));
                    gm_b0_1 t495 = gm_f_push_attrs_a5l439c((void *)NULL, cx, NULL, t492, t494);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t496 = (void *)((uint8_t *)&F.l1);
                        void * t497 = gm_l63;
                        gm_tvul7d1mdc2eq t498;
                        gm_f_dump_expr_l3bbdps((void *)&t498, (void *)NULL, cx, NULL, t497);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t499 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t496, &t498);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t500;
                        GM_ST(void *, (uint8_t *)&t500, (void *)(gm_s167ok8osvuve));
                        GM_ST(uintptr_t, (uint8_t *)&t500 + 8, (uintptr_t)(10));
                        gm_trqfvmjtt4sij t501 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t500, &t501);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb63:;
                {
                    uint8_t t502 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t503 = (uint8_t)(t502 == ((uint8_t)35ULL));
                    if (!t503) {
                        goto gm_lb64;
                    }
                    void * t504 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l64 = t504;
                    void * t505 = gm_l64;
                    gm_f_dump_fn_lit_tchlprc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t505);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb64:;
            }
            {
                {
                    uint8_t t506 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t507 = (uint8_t)(t506 == ((uint8_t)36ULL));
                    if (!t507) {
                        goto gm_lb65;
                    }
                    void * t508 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l65 = t508;
                    {
                        void * t509 = (void *)((uint8_t *)&F.l1);
                        void * t510 = gm_l65;
                        void * t511 = GM_LD(void *, ((uint8_t *)t510));
                        gm_tvul7d1mdc2eq t512;
                        gm_f_dump_expr_l3bbdps((void *)&t512, (void *)NULL, cx, NULL, t511);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t513 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t509, &t512);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t514 = gm_l65;
                    gm_b16_8 t515 = GM_LD(gm_b16_8, (((uint8_t *)t514) + 8));
                    gm_l66 = t515;
                    gm_l67 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t516 = gm_l67;
                            uint64_t t517 = GM_LD(uint64_t, (((uint8_t *)&gm_l66) + 8));
                            uint8_t t518 = (t516 < t517);
                            if (!t518) {
                                goto gm_lb66;
                            }
                            {
                                void * t519 = GM_LD(void *, ((uint8_t *)&gm_l66));
                                uint64_t t520 = GM_LD(uint64_t, (((uint8_t *)&gm_l66) + 8));
                                uint64_t t521 = gm_l67;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l68), (((uint8_t *)t519) + (uintptr_t)t521 * 72), 72);
                                        }
                                        {
                                            void * t522 = (void *)((uint8_t *)&F.l1);
                                            void * t523 = (void *)((uint8_t *)&F.l68);
                                            gm_tvul7d1mdc2eq t524;
                                            gm_f_dump_clause_kje51q9((void *)&t524, (void *)NULL, cx, NULL, t523);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t525 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t522, &t524);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb69;
                                    }
gm_lb70:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 434, 13);
                                }
gm_lb69:;
                            }
gm_lb68:;
                            uint64_t t526 = gm_l67;
                            uint64_t r527; bool o528 = __builtin_add_overflow(t526, ((uint64_t)1ULL), &r527);
                            uint64_t t529 = r527;
                            gm_l67 = t529;
                        }
                    }
gm_lb66:;
                    {
                        gm_b16_8 t530;
                        GM_ST(void *, (uint8_t *)&t530, (void *)(gm_sic5vsema0r36));
                        GM_ST(uintptr_t, (uint8_t *)&t530 + 8, (uintptr_t)(7));
                        gm_trqfvmjtt4sij t531 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t530, &t531);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb65:;
                {
                    uint8_t t532 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t533 = (uint8_t)(t532 == ((uint8_t)37ULL));
                    if (!t533) {
                        goto gm_lb71;
                    }
                    {
                        memmove(((uint8_t *)&gm_l69), ((((uint8_t *)t134) + 8) + 8), 24);
                    }
                    {
                        gm_b16_8 t534;
                        GM_ST(void *, (uint8_t *)&t534, (void *)(gm_sg3kpa3h16no3));
                        GM_ST(uintptr_t, (uint8_t *)&t534 + 8, (uintptr_t)(6));
                        gm_tvul7d1mdc2eq t535;
                        gm_f_str_lit_a2k13t3((void *)&t535, (void *)NULL, cx, NULL, &(*(gm_tibupt4dmcqai *)((uint8_t *)&gm_l69)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t534, &t535);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb71:;
                {
                    uint8_t t536 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t537 = (uint8_t)(t536 == ((uint8_t)38ULL));
                    if (!t537) {
                        goto gm_lb72;
                    }
                    void * t538 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l70 = t538;
                    {
                        void * t539 = (void *)((uint8_t *)&F.l1);
                        void * t540 = gm_l70;
                        gm_tvul7d1mdc2eq t541;
                        gm_f_str_lit_a2k13t3((void *)&t541, (void *)NULL, cx, NULL, &(*(gm_tibupt4dmcqai *)((uint8_t *)t540)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t542 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t539, &t541);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t543 = gm_l70;
                    gm_b16_8 t544 = GM_LD(gm_b16_8, (((uint8_t *)t543) + 24));
                    gm_l71 = t544;
                    gm_l72 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t545 = gm_l72;
                            uint64_t t546 = GM_LD(uint64_t, (((uint8_t *)&gm_l71) + 8));
                            uint8_t t547 = (t545 < t546);
                            if (!t547) {
                                goto gm_lb73;
                            }
                            {
                                void * t548 = GM_LD(void *, ((uint8_t *)&gm_l71));
                                uint64_t t549 = GM_LD(uint64_t, (((uint8_t *)&gm_l71) + 8));
                                uint64_t t550 = gm_l72;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l73), (((uint8_t *)t548) + (uintptr_t)t550 * 144), 144);
                                        }
                                        {
                                            void * t551 = (void *)((uint8_t *)&F.l1);
                                            void * t552 = (void *)((uint8_t *)&F.l73);
                                            gm_tvul7d1mdc2eq t553;
                                            gm_f_dump_foreign_member_vrht12f((void *)&t553, (void *)NULL, cx, NULL, t552);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t554 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t551, &t553);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb76;
                                    }
gm_lb77:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 440, 13);
                                }
gm_lb76:;
                            }
gm_lb75:;
                            uint64_t t555 = gm_l72;
                            uint64_t r556; bool o557 = __builtin_add_overflow(t555, ((uint64_t)1ULL), &r556);
                            uint64_t t558 = r556;
                            gm_l72 = t558;
                        }
                    }
gm_lb73:;
                    {
                        gm_b16_8 t559;
                        GM_ST(void *, (uint8_t *)&t559, (void *)(gm_sv0fbf330lmcd));
                        GM_ST(uintptr_t, (uint8_t *)&t559 + 8, (uintptr_t)(7));
                        gm_trqfvmjtt4sij t560 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t559, &t560);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb72:;
            }
            {
                {
                    uint8_t t561 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t562 = (uint8_t)(t561 == ((uint8_t)39ULL));
                    if (!t562) {
                        goto gm_lb78;
                    }
                    void * t563 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l74 = t563;
                    void * t564 = gm_l74;
                    gm_f_dump_if_3qo5nul((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t564);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb78:;
                {
                    uint8_t t565 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t566 = (uint8_t)(t565 == ((uint8_t)40ULL));
                    if (!t566) {
                        goto gm_lb79;
                    }
                    void * t567 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l75 = t567;
                    {
                        void * t568 = (void *)((uint8_t *)&F.l1);
                        void * t569 = gm_l75;
                        void * t570 = GM_LD(void *, ((uint8_t *)t569));
                        gm_tvul7d1mdc2eq t571;
                        gm_f_dump_expr_l3bbdps((void *)&t571, (void *)NULL, cx, NULL, t570);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t572 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t568, &t571);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t573 = gm_l75;
                    gm_b16_8 t574 = GM_LD(gm_b16_8, (((uint8_t *)t573) + 8));
                    gm_l76 = t574;
                    gm_l77 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t575 = gm_l77;
                            uint64_t t576 = GM_LD(uint64_t, (((uint8_t *)&gm_l76) + 8));
                            uint8_t t577 = (t575 < t576);
                            if (!t577) {
                                goto gm_lb80;
                            }
                            {
                                void * t578 = GM_LD(void *, ((uint8_t *)&gm_l76));
                                uint64_t t579 = GM_LD(uint64_t, (((uint8_t *)&gm_l76) + 8));
                                uint64_t t580 = gm_l77;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l78), (((uint8_t *)t578) + (uintptr_t)t580 * 48), 48);
                                        }
                                        {
                                            void * t581 = (void *)((uint8_t *)&F.l1);
                                            void * t582 = (void *)((uint8_t *)&F.l78);
                                            gm_tvul7d1mdc2eq t583;
                                            gm_f_dump_arm_8jsad7u((void *)&t583, (void *)NULL, cx, NULL, t582);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t584 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t581, &t583);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb83;
                                    }
gm_lb84:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 446, 13);
                                }
gm_lb83:;
                            }
gm_lb82:;
                            uint64_t t585 = gm_l77;
                            uint64_t r586; bool o587 = __builtin_add_overflow(t585, ((uint64_t)1ULL), &r586);
                            uint64_t t588 = r586;
                            gm_l77 = t588;
                        }
                    }
gm_lb80:;
                    {
                        gm_b16_8 t589;
                        GM_ST(void *, (uint8_t *)&t589, (void *)(gm_s8m5q4i8uoe5j));
                        GM_ST(uintptr_t, (uint8_t *)&t589 + 8, (uintptr_t)(5));
                        gm_trqfvmjtt4sij t590 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t589, &t590);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb79:;
                {
                    uint8_t t591 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t592 = (uint8_t)(t591 == ((uint8_t)41ULL));
                    if (!t592) {
                        goto gm_lb85;
                    }
                    void * t593 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l79 = t593;
                    {
                        {
                            {
                                void * t594 = gm_l79;
                                uint8_t t595 = (uint8_t)((((uint8_t *)t594))[32] != 0);
                                if (!t595) {
                                    goto gm_lb87;
                                }
                                memmove(((uint8_t *)&gm_l80), ((uint8_t *)t594), 32);
                            }
                            {
                                void * t596 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t597;
                                GM_ST(void *, (uint8_t *)&t597, (void *)(gm_su137hja0ebcd));
                                GM_ST(uintptr_t, (uint8_t *)&t597 + 8, (uintptr_t)(5));
                                gm_tvul7d1mdc2eq t598;
                                gm_f_ident_sx_kd0v352((void *)&t598, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l80)));
                                gm_tvul7d1mdc2eq t599;
                                gm_f_node1_gpsjtpc((void *)&t599, (void *)NULL, cx, NULL, t597, &t598);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t600 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t596, &t599);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb86;
                        }
gm_lb87:;
                    }
gm_lb86:;
                    {
                        gm_trqfvmjtt4sij t601;
                        gm_f_list_ccsq5cl((void *)&t601, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l81 = t601;
                    }
                    void * t602 = gm_l79;
                    gm_b16_8 t603 = GM_LD(gm_b16_8, (((uint8_t *)t602) + 40));
                    gm_b16_8 t604 = GM_LD(gm_b16_8, ((uint8_t *)&t603));
                    gm_l82 = t604;
                    gm_l83 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t605 = gm_l83;
                            uint64_t t606 = GM_LD(uint64_t, (((uint8_t *)&gm_l82) + 8));
                            uint8_t t607 = (t605 < t606);
                            if (!t607) {
                                goto gm_lb88;
                            }
                            {
                                {
                                    uint64_t t608 = gm_l83;
                                    void * t609 = GM_LD(void *, ((uint8_t *)&gm_l82));
                                    uint64_t t610 = GM_LD(uint64_t, (((uint8_t *)&gm_l82) + 8));
                                    uint64_t t611 = gm_l83;
                                    gm_t5si4verbkncp t612 = GM_LD(gm_t5si4verbkncp, (((uint8_t *)t609) + (uintptr_t)t611 * 96));
                                    GM_ST(uint64_t, ((uint8_t *)&gm_l116 + 0), t608);
                                    GM_ST(gm_t5si4verbkncp, ((uint8_t *)&gm_l116 + 8), t612);
                                }
                                {
                                    {
                                        uint64_t t613 = GM_LD(uint64_t, ((uint8_t *)&gm_l116));
                                        gm_l84 = t613;
                                        {
                                            memmove(((uint8_t *)&F.l85), (((uint8_t *)&gm_l116) + 8), 96);
                                        }
                                        {
                                            {
                                                uint64_t t614 = gm_l84;
                                                void * t615 = gm_l79;
                                                uint64_t t616 = GM_LD(uint64_t, ((((uint8_t *)t615) + 56) + 8));
                                                uint8_t t617 = (t614 < t616);
                                                if (!t617) {
                                                    goto gm_lb94;
                                                }
                                                void * t618 = gm_l79;
                                                void * t619 = GM_LD(void *, (((uint8_t *)t618) + 56));
                                                uint64_t t620 = GM_LD(uint64_t, ((((uint8_t *)t618) + 56) + 8));
                                                uint64_t t621 = gm_l84;
                                                if ((uintptr_t)t621 >= (uintptr_t)(t620)) gm_trap_index((uintptr_t)t621, t620, gm_srck6bk8q21r07v, 453, 51);
                                                uint8_t t622 = (uint8_t)(((((uint8_t *)t619) + (uintptr_t)t621 * 24))[16] != 0);
                                                if (!t622) {
                                                    goto gm_lb94;
                                                }
                                                gm_b16_8 t623 = GM_LD(gm_b16_8, (((uint8_t *)t619) + (uintptr_t)t621 * 24));
                                                gm_l86 = t623;
                                                {
                                                    gm_trqfvmjtt4sij t624;
                                                    gm_f_list_ccsq5cl((void *)&t624, (void *)NULL, cx, NULL);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    F.l87 = t624;
                                                }
                                                gm_b16_8 t625 = gm_l86;
                                                gm_l88 = t625;
                                                gm_l89 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t626 = gm_l89;
                                                        uint64_t t627 = GM_LD(uint64_t, (((uint8_t *)&gm_l88) + 8));
                                                        uint8_t t628 = (t626 < t627);
                                                        if (!t628) {
                                                            goto gm_lb95;
                                                        }
                                                        {
                                                            void * t629 = GM_LD(void *, ((uint8_t *)&gm_l88));
                                                            uint64_t t630 = GM_LD(uint64_t, (((uint8_t *)&gm_l88) + 8));
                                                            uint64_t t631 = gm_l89;
                                                            {
                                                                {
                                                                    {
                                                                        memmove(((uint8_t *)&F.l90), (((uint8_t *)t629) + (uintptr_t)t631 * 96), 96);
                                                                    }
                                                                    {
                                                                        void * t632 = (void *)((uint8_t *)&F.l87);
                                                                        void * t633 = (void *)((uint8_t *)&F.l90);
                                                                        gm_tvul7d1mdc2eq t634;
                                                                        gm_f_dump_expr_l3bbdps((void *)&t634, (void *)NULL, cx, NULL, t633);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_b0_1 t635 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t632, &t634);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                    }
                                                                    goto gm_lb98;
                                                                }
gm_lb99:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 455, 21);
                                                            }
gm_lb98:;
                                                        }
gm_lb97:;
                                                        uint64_t t636 = gm_l89;
                                                        uint64_t r637; bool o638 = __builtin_add_overflow(t636, ((uint64_t)1ULL), &r637);
                                                        uint64_t t639 = r637;
                                                        gm_l89 = t639;
                                                    }
                                                }
gm_lb95:;
                                                {
                                                    void * t640 = (void *)((uint8_t *)&F.l81);
                                                    gm_b16_8 t641;
                                                    GM_ST(void *, (uint8_t *)&t641, (void *)(gm_sj0a5a8ppusus));
                                                    GM_ST(uintptr_t, (uint8_t *)&t641 + 8, (uintptr_t)(8));
                                                    gm_tvul7d1mdc2eq t642;
                                                    gm_f_node_dm1r8dn((void *)&t642, (void *)NULL, cx, NULL, t641, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l87)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t643 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t640, &t642);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb93;
                                            }
gm_lb94:;
                                        }
gm_lb93:;
                                        {
                                            void * t644 = (void *)((uint8_t *)&F.l81);
                                            void * t645 = (void *)((uint8_t *)&F.l85);
                                            gm_tvul7d1mdc2eq t646;
                                            gm_f_dump_expr_l3bbdps((void *)&t646, (void *)NULL, cx, NULL, t645);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t647 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t644, &t646);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb91;
                                    }
gm_lb92:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 452, 13);
                                }
gm_lb91:;
                            }
gm_lb90:;
                            uint64_t t648 = gm_l83;
                            uint64_t r649; bool o650 = __builtin_add_overflow(t648, ((uint64_t)1ULL), &r649);
                            uint64_t t651 = r649;
                            gm_l83 = t651;
                        }
                    }
gm_lb88:;
                    {
                        void * t652 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t653;
                        GM_ST(void *, (uint8_t *)&t653, (void *)(gm_srj7urnaf6a1u));
                        GM_ST(uintptr_t, (uint8_t *)&t653 + 8, (uintptr_t)(8));
                        gm_tvul7d1mdc2eq t654;
                        gm_f_node_dm1r8dn((void *)&t654, (void *)NULL, cx, NULL, t653, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l81)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t655 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t652, &t654);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            void * t656 = gm_l79;
                            uint8_t t657 = (uint8_t)(GM_LD(void *, (((uint8_t *)t656) + 72)) != 0);
                            if (!t657) {
                                goto gm_lb101;
                            }
                            void * t658 = GM_LD(void *, (((uint8_t *)t656) + 72));
                            gm_l91 = t658;
                            {
                                void * t659 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t660;
                                GM_ST(void *, (uint8_t *)&t660, (void *)(gm_sdl8mgtvebfcs));
                                GM_ST(uintptr_t, (uint8_t *)&t660 + 8, (uintptr_t)(2));
                                void * t661 = gm_l91;
                                gm_tvul7d1mdc2eq t662;
                                gm_f_dump_expr_l3bbdps((void *)&t662, (void *)NULL, cx, NULL, t661);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tvul7d1mdc2eq t663;
                                gm_f_node1_gpsjtpc((void *)&t663, (void *)NULL, cx, NULL, t660, &t662);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t664 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t659, &t663);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb100;
                        }
gm_lb101:;
                    }
gm_lb100:;
                    {
                        void * t665 = (void *)((uint8_t *)&F.l1);
                        void * t666 = gm_l79;
                        void * t667 = (void *)(((uint8_t *)t666) + 80);
                        gm_tvul7d1mdc2eq t668;
                        gm_f_dump_block_5utjqg0((void *)&t668, (void *)NULL, cx, NULL, t667);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t669 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t665, &t668);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t670;
                        GM_ST(void *, (uint8_t *)&t670, (void *)(gm_srri8c6al1v1g));
                        GM_ST(uintptr_t, (uint8_t *)&t670 + 8, (uintptr_t)(4));
                        gm_trqfvmjtt4sij t671 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t670, &t671);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb85:;
            }
            {
                {
                    uint8_t t672 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t673 = (uint8_t)(t672 == ((uint8_t)42ULL));
                    if (!t673) {
                        goto gm_lb102;
                    }
                    void * t674 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l92 = t674;
                    {
                        {
                            {
                                void * t675 = gm_l92;
                                uint8_t t676 = (uint8_t)((((uint8_t *)t675))[32] != 0);
                                if (!t676) {
                                    goto gm_lb104;
                                }
                                memmove(((uint8_t *)&gm_l93), ((uint8_t *)t675), 32);
                            }
                            {
                                void * t677 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t678;
                                GM_ST(void *, (uint8_t *)&t678, (void *)(gm_su137hja0ebcd));
                                GM_ST(uintptr_t, (uint8_t *)&t678 + 8, (uintptr_t)(5));
                                gm_tvul7d1mdc2eq t679;
                                gm_f_ident_sx_kd0v352((void *)&t679, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l93)));
                                gm_tvul7d1mdc2eq t680;
                                gm_f_node1_gpsjtpc((void *)&t680, (void *)NULL, cx, NULL, t678, &t679);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t681 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t677, &t680);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb103;
                        }
gm_lb104:;
                    }
gm_lb103:;
                    {
                        gm_trqfvmjtt4sij t682;
                        gm_f_list_ccsq5cl((void *)&t682, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l94 = t682;
                    }
                    void * t683 = gm_l92;
                    gm_b16_8 t684 = GM_LD(gm_b16_8, (((uint8_t *)t683) + 40));
                    gm_l95 = t684;
                    gm_l96 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t685 = gm_l96;
                            uint64_t t686 = GM_LD(uint64_t, (((uint8_t *)&gm_l95) + 8));
                            uint8_t t687 = (t685 < t686);
                            if (!t687) {
                                goto gm_lb105;
                            }
                            {
                                void * t688 = GM_LD(void *, ((uint8_t *)&gm_l95));
                                uint64_t t689 = GM_LD(uint64_t, (((uint8_t *)&gm_l95) + 8));
                                uint64_t t690 = gm_l96;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l97), (((uint8_t *)t688) + (uintptr_t)t690 * 64), 64);
                                        }
                                        {
                                            void * t691 = (void *)((uint8_t *)&F.l94);
                                            void * t692 = (void *)((uint8_t *)&F.l97);
                                            gm_tvul7d1mdc2eq t693;
                                            gm_f_dump_pattern_q6u5c24((void *)&t693, (void *)NULL, cx, NULL, t692);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t694 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t691, &t693);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb108;
                                    }
gm_lb109:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 468, 13);
                                }
gm_lb108:;
                            }
gm_lb107:;
                            uint64_t t695 = gm_l96;
                            uint64_t r696; bool o697 = __builtin_add_overflow(t695, ((uint64_t)1ULL), &r696);
                            uint64_t t698 = r696;
                            gm_l96 = t698;
                        }
                    }
gm_lb105:;
                    {
                        void * t699 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t700;
                        GM_ST(void *, (uint8_t *)&t700, (void *)(gm_so0ilvhoi1hom));
                        GM_ST(uintptr_t, (uint8_t *)&t700 + 8, (uintptr_t)(4));
                        gm_tvul7d1mdc2eq t701;
                        gm_f_node_dm1r8dn((void *)&t701, (void *)NULL, cx, NULL, t700, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l94)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t702 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t699, &t701);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t703 = (void *)((uint8_t *)&F.l1);
                        void * t704 = gm_l92;
                        void * t705 = GM_LD(void *, (((uint8_t *)t704) + 56));
                        gm_tvul7d1mdc2eq t706;
                        gm_f_dump_expr_l3bbdps((void *)&t706, (void *)NULL, cx, NULL, t705);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t707 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t703, &t706);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t708 = (void *)((uint8_t *)&F.l1);
                        void * t709 = gm_l92;
                        void * t710 = (void *)(((uint8_t *)t709) + 64);
                        gm_tvul7d1mdc2eq t711;
                        gm_f_dump_block_5utjqg0((void *)&t711, (void *)NULL, cx, NULL, t710);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t712 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t708, &t711);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t713;
                        GM_ST(void *, (uint8_t *)&t713, (void *)(gm_scc8p0a9eachg));
                        GM_ST(uintptr_t, (uint8_t *)&t713 + 8, (uintptr_t)(3));
                        gm_trqfvmjtt4sij t714 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t713, &t714);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb102:;
            }
            {
                {
                    uint8_t t715 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t716 = (uint8_t)(t715 == ((uint8_t)43ULL));
                    if (!t716) {
                        goto gm_lb110;
                    }
                    {
                        memmove(((uint8_t *)&F.l98), ((((uint8_t *)t134) + 8) + 8), 40);
                    }
                    {
                        void * t717 = (void *)((uint8_t *)&F.l98);
                        gm_f_dump_block_5utjqg0((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t717);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb110:;
                {
                    uint8_t t718 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t719 = (uint8_t)(t718 == ((uint8_t)44ULL));
                    if (!t719) {
                        goto gm_lb111;
                    }
                    uint8_t t720 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t134) + 8) + 8)) != 0);
                    if (t720) {
                        goto gm_lb111;
                    }
                    {
                        gm_b16_8 t721;
                        GM_ST(void *, (uint8_t *)&t721, (void *)(gm_s277jq8ulrihr));
                        GM_ST(uintptr_t, (uint8_t *)&t721 + 8, (uintptr_t)(6));
                        gm_trqfvmjtt4sij t722 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t721, &t722);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb111:;
                {
                    uint8_t t723 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t724 = (uint8_t)(t723 == ((uint8_t)44ULL));
                    if (!t724) {
                        goto gm_lb112;
                    }
                    uint8_t t725 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t134) + 8) + 8)) != 0);
                    if (!t725) {
                        goto gm_lb112;
                    }
                    void * t726 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l99 = t726;
                    {
                        gm_b16_8 t727;
                        GM_ST(void *, (uint8_t *)&t727, (void *)(gm_s277jq8ulrihr));
                        GM_ST(uintptr_t, (uint8_t *)&t727 + 8, (uintptr_t)(6));
                        void * t728 = gm_l99;
                        gm_tvul7d1mdc2eq t729;
                        gm_f_dump_expr_l3bbdps((void *)&t729, (void *)NULL, cx, NULL, t728);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t727, &t729);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb112:;
                {
                    uint8_t t730 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t731 = (uint8_t)(t730 == ((uint8_t)45ULL));
                    if (!t731) {
                        goto gm_lb113;
                    }
                    {
                        memmove(((uint8_t *)&F.l100), ((((uint8_t *)t134) + 8) + 8), 48);
                    }
                    {
                        {
                            uint8_t t732 = (uint8_t)((((uint8_t *)&F.l100))[32] != 0);
                            if (!t732) {
                                goto gm_lb115;
                            }
                            {
                                memmove(((uint8_t *)&gm_l101), ((uint8_t *)&F.l100), 32);
                            }
                            {
                                void * t733 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t734;
                                GM_ST(void *, (uint8_t *)&t734, (void *)(gm_su137hja0ebcd));
                                GM_ST(uintptr_t, (uint8_t *)&t734 + 8, (uintptr_t)(5));
                                gm_tvul7d1mdc2eq t735;
                                gm_f_ident_sx_kd0v352((void *)&t735, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l101)));
                                gm_tvul7d1mdc2eq t736;
                                gm_f_node1_gpsjtpc((void *)&t736, (void *)NULL, cx, NULL, t734, &t735);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t737 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t733, &t736);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb114;
                        }
gm_lb115:;
                    }
gm_lb114:;
                    {
                        {
                            uint8_t t738 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l100) + 40)) != 0);
                            if (!t738) {
                                goto gm_lb117;
                            }
                            void * t739 = GM_LD(void *, (((uint8_t *)&F.l100) + 40));
                            gm_l102 = t739;
                            void * t740 = (void *)((uint8_t *)&F.l1);
                            void * t741 = gm_l102;
                            gm_tvul7d1mdc2eq t742;
                            gm_f_dump_expr_l3bbdps((void *)&t742, (void *)NULL, cx, NULL, t741);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t743 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t740, &t742);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb116;
                        }
gm_lb117:;
                    }
gm_lb116:;
                    {
                        gm_b16_8 t744;
                        GM_ST(void *, (uint8_t *)&t744, (void *)(gm_s8av3ru5o85v4));
                        GM_ST(uintptr_t, (uint8_t *)&t744 + 8, (uintptr_t)(5));
                        gm_trqfvmjtt4sij t745 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t744, &t745);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb113:;
            }
            {
                {
                    uint8_t t746 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t747 = (uint8_t)(t746 == ((uint8_t)46ULL));
                    if (!t747) {
                        goto gm_lb118;
                    }
                    uint8_t t748 = (uint8_t)((((((uint8_t *)t134) + 8) + 8))[32] != 0);
                    if (t748) {
                        goto gm_lb118;
                    }
                    {
                        gm_b16_8 t749;
                        GM_ST(void *, (uint8_t *)&t749, (void *)(gm_sr31o7m0aohvd));
                        GM_ST(uintptr_t, (uint8_t *)&t749 + 8, (uintptr_t)(8));
                        gm_trqfvmjtt4sij t750 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t749, &t750);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb118:;
                {
                    uint8_t t751 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t752 = (uint8_t)(t751 == ((uint8_t)46ULL));
                    if (!t752) {
                        goto gm_lb119;
                    }
                    uint8_t t753 = (uint8_t)((((((uint8_t *)t134) + 8) + 8))[32] != 0);
                    if (!t753) {
                        goto gm_lb119;
                    }
                    {
                        memmove(((uint8_t *)&gm_l103), ((((uint8_t *)t134) + 8) + 8), 32);
                    }
                    {
                        gm_b16_8 t754;
                        GM_ST(void *, (uint8_t *)&t754, (void *)(gm_sr31o7m0aohvd));
                        GM_ST(uintptr_t, (uint8_t *)&t754 + 8, (uintptr_t)(8));
                        gm_b16_8 t755;
                        GM_ST(void *, (uint8_t *)&t755, (void *)(gm_su137hja0ebcd));
                        GM_ST(uintptr_t, (uint8_t *)&t755 + 8, (uintptr_t)(5));
                        gm_tvul7d1mdc2eq t756;
                        gm_f_ident_sx_kd0v352((void *)&t756, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l103)));
                        gm_tvul7d1mdc2eq t757;
                        gm_f_node1_gpsjtpc((void *)&t757, (void *)NULL, cx, NULL, t755, &t756);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t754, &t757);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb119:;
                {
                    uint8_t t758 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t759 = (uint8_t)(t758 == ((uint8_t)47ULL));
                    if (!t759) {
                        goto gm_lb120;
                    }
                    gm_t3mf58gv9kf3n t760 = GM_LD(gm_t3mf58gv9kf3n, ((((uint8_t *)t134) + 8) + 8));
                    gm_l104 = t760;
                    {
                        void * t761 = (void *)((uint8_t *)&F.l1);
                        void * t762 = GM_LD(void *, ((uint8_t *)&gm_l104));
                        gm_tvul7d1mdc2eq t763;
                        gm_f_dump_expr_l3bbdps((void *)&t763, (void *)NULL, cx, NULL, t762);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t764 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t761, &t763);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t765 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l104) + 8)) != 0);
                            if (!t765) {
                                goto gm_lb122;
                            }
                            void * t766 = GM_LD(void *, (((uint8_t *)&gm_l104) + 8));
                            gm_l105 = t766;
                            void * t767 = (void *)((uint8_t *)&F.l1);
                            void * t768 = gm_l105;
                            gm_tvul7d1mdc2eq t769;
                            gm_f_dump_expr_l3bbdps((void *)&t769, (void *)NULL, cx, NULL, t768);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t770 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t767, &t769);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb121;
                        }
gm_lb122:;
                    }
gm_lb121:;
                    {
                        gm_b16_8 t771;
                        GM_ST(void *, (uint8_t *)&t771, (void *)(gm_sn6sqlran7h3r));
                        GM_ST(uintptr_t, (uint8_t *)&t771 + 8, (uintptr_t)(6));
                        gm_trqfvmjtt4sij t772 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t771, &t772);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb120:;
                {
                    uint8_t t773 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t774 = (uint8_t)(t773 == ((uint8_t)48ULL));
                    if (!t774) {
                        goto gm_lb123;
                    }
                    {
                        memmove(((uint8_t *)&F.l106), ((((uint8_t *)t134) + 8) + 8), 56);
                    }
                    {
                        void * t775 = (void *)((uint8_t *)&F.l1);
                        gm_tvul7d1mdc2eq t776;
                        gm_f_ident_sx_kd0v352((void *)&t776, &(*(gm_t08olq97rscn3 *)((uint8_t *)&F.l106)));
                        gm_b0_1 t777 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t775, &t776);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t778 = (uint8_t)(((((uint8_t *)&F.l106) + 32))[16] != 0);
                            if (!t778) {
                                goto gm_lb125;
                            }
                            gm_b16_8 t779 = GM_LD(gm_b16_8, (((uint8_t *)&F.l106) + 32));
                            gm_l107 = t779;
                            {
                                gm_trqfvmjtt4sij t780;
                                gm_f_list_ccsq5cl((void *)&t780, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l108 = t780;
                            }
                            gm_b16_8 t781 = gm_l107;
                            gm_l109 = t781;
                            gm_l110 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t782 = gm_l110;
                                    uint64_t t783 = GM_LD(uint64_t, (((uint8_t *)&gm_l109) + 8));
                                    uint8_t t784 = (t782 < t783);
                                    if (!t784) {
                                        goto gm_lb126;
                                    }
                                    {
                                        void * t785 = GM_LD(void *, ((uint8_t *)&gm_l109));
                                        uint64_t t786 = GM_LD(uint64_t, (((uint8_t *)&gm_l109) + 8));
                                        uint64_t t787 = gm_l110;
                                        {
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l111), (((uint8_t *)t785) + (uintptr_t)t787 * 152), 152);
                                                }
                                                {
                                                    void * t788 = (void *)((uint8_t *)&F.l108);
                                                    void * t789 = (void *)((uint8_t *)&F.l111);
                                                    gm_tvul7d1mdc2eq t790;
                                                    gm_f_dump_arg_9iv8pdv((void *)&t790, (void *)NULL, cx, NULL, t789);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t791 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t788, &t790);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb129;
                                            }
gm_lb130:;
                                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 493, 17);
                                        }
gm_lb129:;
                                    }
gm_lb128:;
                                    uint64_t t792 = gm_l110;
                                    uint64_t r793; bool o794 = __builtin_add_overflow(t792, ((uint64_t)1ULL), &r793);
                                    uint64_t t795 = r793;
                                    gm_l110 = t795;
                                }
                            }
gm_lb126:;
                            {
                                void * t796 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t797;
                                GM_ST(void *, (uint8_t *)&t797, (void *)(gm_s20t5qopq8n9u));
                                GM_ST(uintptr_t, (uint8_t *)&t797 + 8, (uintptr_t)(4));
                                gm_tvul7d1mdc2eq t798;
                                gm_f_node_dm1r8dn((void *)&t798, (void *)NULL, cx, NULL, t797, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l108)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t799 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t796, &t798);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb124;
                        }
gm_lb125:;
                    }
gm_lb124:;
                    {
                        gm_b16_8 t800;
                        GM_ST(void *, (uint8_t *)&t800, (void *)(gm_s3t7gv740qicd));
                        GM_ST(uintptr_t, (uint8_t *)&t800 + 8, (uintptr_t)(9));
                        gm_trqfvmjtt4sij t801 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t800, &t801);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb123:;
            }
            {
                {
                    uint8_t t802 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t803 = (uint8_t)(t802 == ((uint8_t)49ULL));
                    if (!t803) {
                        goto gm_lb131;
                    }
                    gm_b16_8 t804;
                    GM_ST(void *, (uint8_t *)&t804, (void *)(gm_s79s3h98matgr));
                    GM_ST(uintptr_t, (uint8_t *)&t804 + 8, (uintptr_t)(5));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 0), ((uint8_t)0ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 8), t804);
                    goto gm_fdone;
                }
gm_lb131:;
                gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 346, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l112), 32);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_dump_file_cno3fos(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_dump_file_cno3fos F;
    void * gm_l0; /* f */
    void * gm_l1; /* out */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 313u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tvul7d1mdc2eq gm_l6;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_ccsq5cl((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t7;
    }
    void * t8 = gm_l0;
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)t8));
    gm_l3 = t9;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l4;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t15 = gm_l4;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t13) + (uintptr_t)t15 * 160), 160);
                        }
                        {
                            void * t16 = (void *)((uint8_t *)&F.l2);
                            void * t17 = (void *)((uint8_t *)&F.l5);
                            gm_tvul7d1mdc2eq t18;
                            gm_f_dump_item_bs3lq5m((void *)&t18, (void *)NULL, cx, NULL, t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t19 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t16, &t18);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 19, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t20 = gm_l4;
            uint64_t r21; bool o22 = __builtin_add_overflow(t20, ((uint64_t)1ULL), &r21);
            uint64_t t23 = r21;
            gm_l4 = t23;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t24;
        GM_ST(void *, (uint8_t *)&t24, (void *)(gm_sl5jkfh6104lp));
        GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(4));
        gm_tvul7d1mdc2eq t25;
        gm_f_bnode_hu9fd4q((void *)&t25, (void *)NULL, cx, NULL, t24, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t25;
    }
    void * t26 = (void *)((uint8_t *)&gm_l6);
    void * t27 = gm_l1;
    gm_b0_1 t28 = gm_f_render_7k3fqtk((void *)NULL, cx, NULL, t26, ((int64_t)0LL), t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t29 = gm_l1;
    gm_b0_1 t30 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t29, ((uint8_t)10ULL));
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
inline __attribute__((aligned(4))) void gm_f_dump_fn_lit_tchlprc(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_fn_lit_tchlprc F;
    void * gm_l0; /* f */
    gm_tvul7d1mdc2eq gm_l2; /* w */
    void * gm_l4; /* e */
    GM_STACK_CHECK(&F, 373u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4eh5qkgoio6s gm_l5;
    gm_tvul7d1mdc2eq gm_l6;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_ccsq5cl((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t7;
    }
    {
        {
            {
                void * t8 = gm_l0;
                gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)t8) + 72));
                gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
                gm_f_dump_constraints_68aa75n((void *)&gm_l5, (void *)NULL, cx, NULL, t10);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l5))[32] != 0);
            if (!t11) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l2), ((uint8_t *)&gm_l5), 32);
            }
            {
                void * t12 = (void *)((uint8_t *)&F.l1);
                gm_b0_1 t13 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t12, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l2)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t14 = (void *)((uint8_t *)&F.l1);
        void * t15 = gm_l0;
        {
            {
                uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)t15) + 88) + 0));
                uint8_t t17 = (uint8_t)(t16 == ((uint8_t)0ULL));
                if (!t17) {
                    goto gm_lb4;
                }
                {
                    memmove(((uint8_t *)&F.l3), ((((uint8_t *)t15) + 88) + 8), 40);
                }
                {
                    void * t18 = (void *)((uint8_t *)&F.l3);
                    gm_f_dump_block_5utjqg0((void *)&gm_l6, (void *)NULL, cx, NULL, t18);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb3;
            }
gm_lb4:;
            {
                uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t15) + 88) + 0));
                uint8_t t20 = (uint8_t)(t19 == ((uint8_t)1ULL));
                if (!t20) {
                    goto gm_lb5;
                }
                void * t21 = GM_LD(void *, ((((uint8_t *)t15) + 88) + 8));
                gm_l4 = t21;
                {
                    gm_b16_8 t22;
                    GM_ST(void *, (uint8_t *)&t22, (void *)(gm_sm8obe455p2d9));
                    GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(2));
                    void * t23 = gm_l4;
                    gm_tvul7d1mdc2eq t24;
                    gm_f_dump_expr_l3bbdps((void *)&t24, (void *)NULL, cx, NULL, t23);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_f_node1_gpsjtpc((void *)&gm_l6, (void *)NULL, cx, NULL, t22, &t24);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb3;
            }
gm_lb5:;
            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 587, 15);
        }
gm_lb3:;
        gm_b0_1 t25 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t14, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l6)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(gm_s579fb7l5l6df));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(2));
        void * t27 = gm_l0;
        void * t28 = (void *)((uint8_t *)t27);
        gm_trqfvmjtt4sij t29 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_dump_fn_sig_4ip3qer((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t26, t28, &t29);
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
inline __attribute__((aligned(4))) void gm_f_dump_fn_sig_4ip3qer(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1, const void * a2) {
    struct gm_fr_dump_fn_sig_4ip3qer F;
    gm_b16_8 gm_l0; /* head */
    void * gm_l1; /* sig */
    void * gm_l4; /* r */
    gm_b16_8 gm_l5; /* e */
    GM_STACK_CHECK(&F, 539u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    {
        gm_trqfvmjtt4sij t6;
        gm_f_list_ccsq5cl((void *)&t6, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t6;
    }
    {
        void * t7 = (void *)((uint8_t *)&F.l3);
        void * t8 = gm_l1;
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)t8));
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tvul7d1mdc2eq t11;
        gm_f_dump_params_vfgaabj((void *)&t11, (void *)NULL, cx, NULL, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t12 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t7, &t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t13 = gm_l1;
    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t13) + 16));
    if (t14) {
        void * t15 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t16;
        GM_ST(void *, (uint8_t *)&t16, (void *)(gm_sqpev88g6capg));
        GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(8));
        gm_tvul7d1mdc2eq t17;
        GM_ST(uint8_t, (uint8_t *)&t17 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t17 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t17 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t17 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 8), t16);
        gm_b0_1 t18 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t15, &t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            void * t19 = gm_l1;
            uint8_t t20 = (uint8_t)(GM_LD(void *, (((uint8_t *)t19) + 24)) != 0);
            if (!t20) {
                goto gm_lb2;
            }
            void * t21 = GM_LD(void *, (((uint8_t *)t19) + 24));
            gm_l4 = t21;
            {
                void * t22 = (void *)((uint8_t *)&F.l3);
                gm_b16_8 t23;
                GM_ST(void *, (uint8_t *)&t23, (void *)(gm_s1k3lfare8sei));
                GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(3));
                void * t24 = gm_l4;
                gm_tvul7d1mdc2eq t25;
                gm_f_dump_expr_l3bbdps((void *)&t25, (void *)NULL, cx, NULL, t24);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t26;
                gm_f_node1_gpsjtpc((void *)&t26, (void *)NULL, cx, NULL, t23, &t25);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t27 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t22, &t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t28 = gm_l1;
            uint8_t t29 = (uint8_t)(((((uint8_t *)t28) + 32))[16] != 0);
            if (!t29) {
                goto gm_lb4;
            }
            gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)t28) + 32));
            gm_l5 = t30;
            void * t31 = (void *)((uint8_t *)&F.l3);
            gm_b16_8 t32 = gm_l5;
            gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
            gm_tvul7d1mdc2eq t34;
            gm_f_dump_effects_4fqcm0g((void *)&t34, (void *)NULL, cx, NULL, t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t35 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t31, &t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    void * t36 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&t37));
    gm_b0_1 t39 = gm_f_extend_i72a9oi((void *)NULL, cx, NULL, t36, t38);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t40 = gm_l0;
        gm_trqfvmjtt4sij t41 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t40, &t41);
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
inline __attribute__((aligned(4))) void gm_f_dump_foreign_member_vrht12f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_foreign_member_vrht12f F;
    void * gm_l0; /* m */
    gm_t08olq97rscn3 gm_l2; /* n */
    gm_t08olq97rscn3 gm_l4; /* n */
    void * gm_l5; /* ty */
    GM_STACK_CHECK(&F, 564u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l6;
    {
        gm_trqfvmjtt4sij t5;
        gm_f_list_ccsq5cl((void *)&t5, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t5;
    }
    void * t6 = (void *)((uint8_t *)&F.l1);
    void * t7 = gm_l0;
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)t7));
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
    gm_b0_1 t10 = gm_f_push_attrs_a5l439c((void *)NULL, cx, NULL, t6, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t11 = gm_l0;
    {
        {
            uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)t11) + 16) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)0ULL));
            if (!t13) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l2), ((((uint8_t *)t11) + 16) + 8), 32);
            }
            {
                memmove(((uint8_t *)&F.l3), (((((uint8_t *)t11) + 16) + 8) + 32), 72);
            }
            {
                void * t14 = (void *)((uint8_t *)&F.l1);
                gm_tvul7d1mdc2eq t15;
                gm_f_ident_sx_kd0v352((void *)&t15, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l2)));
                gm_b0_1 t16 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t14, &t15);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t17 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t18;
                GM_ST(void *, (uint8_t *)&t18, (void *)(gm_s252dj7ek002d));
                GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(7));
                void * t19 = (void *)((uint8_t *)&F.l3);
                gm_trqfvmjtt4sij t20;
                gm_f_list_ccsq5cl((void *)&t20, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t21;
                gm_f_dump_fn_sig_4ip3qer((void *)&t21, (void *)NULL, cx, NULL, t18, t19, &t20);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t22 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t17, &t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t23;
                GM_ST(void *, (uint8_t *)&t23, (void *)(gm_se31bb9e7icn2));
                GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(10));
                gm_trqfvmjtt4sij t24 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t23, &t24);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb2:;
        {
            uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t11) + 16) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)1ULL));
            if (!t26) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&gm_l4), ((((uint8_t *)t11) + 16) + 8), 32);
            }
            void * t27 = GM_LD(void *, (((((uint8_t *)t11) + 16) + 8) + 32));
            gm_l5 = t27;
            {
                void * t28 = (void *)((uint8_t *)&F.l1);
                gm_tvul7d1mdc2eq t29;
                gm_f_ident_sx_kd0v352((void *)&t29, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l4)));
                gm_b0_1 t30 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t28, &t29);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t31 = (void *)((uint8_t *)&F.l1);
                void * t32 = gm_l5;
                gm_tvul7d1mdc2eq t33;
                gm_f_dump_expr_l3bbdps((void *)&t33, (void *)NULL, cx, NULL, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t34 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t31, &t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t35;
                GM_ST(void *, (uint8_t *)&t35, (void *)(gm_saufuk3rs2i2m));
                GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(14));
                gm_trqfvmjtt4sij t36 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t35, &t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 688, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l6), 32);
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
inline __attribute__((aligned(4))) void gm_f_dump_handler_decl_htmrmsf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_handler_decl_htmrmsf F;
    void * gm_l0; /* h */
    gm_b16_8 gm_l2; /* p */
    gm_b16_8 gm_l3; /* e */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 643u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t11;
        gm_f_list_ccsq5cl((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t11;
    }
    {
        {
            void * t12 = gm_l0;
            uint8_t t13 = (uint8_t)((((uint8_t *)t12))[16] != 0);
            if (!t13) {
                goto gm_lb2;
            }
            gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)t12));
            gm_l2 = t14;
            void * t15 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t16 = gm_l2;
            gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
            gm_tvul7d1mdc2eq t18;
            gm_f_dump_params_vfgaabj((void *)&t18, (void *)NULL, cx, NULL, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t19 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t15, &t18);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t20 = (void *)((uint8_t *)&F.l1);
        void * t21 = gm_l0;
        void * t22 = GM_LD(void *, (((uint8_t *)t21) + 24));
        gm_tvul7d1mdc2eq t23;
        gm_f_dump_expr_l3bbdps((void *)&t23, (void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t24 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t20, &t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t25 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(gm_scc8p0a9eachg));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(3));
        void * t27 = gm_l0;
        void * t28 = GM_LD(void *, (((uint8_t *)t27) + 32));
        gm_tvul7d1mdc2eq t29;
        gm_f_dump_expr_l3bbdps((void *)&t29, (void *)NULL, cx, NULL, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tvul7d1mdc2eq t30;
        gm_f_node1_gpsjtpc((void *)&t30, (void *)NULL, cx, NULL, t26, &t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t31 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t25, &t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            void * t32 = gm_l0;
            uint8_t t33 = (uint8_t)(((((uint8_t *)t32) + 40))[16] != 0);
            if (!t33) {
                goto gm_lb4;
            }
            gm_b16_8 t34 = GM_LD(gm_b16_8, (((uint8_t *)t32) + 40));
            gm_l3 = t34;
            void * t35 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t36 = gm_l3;
            gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
            gm_tvul7d1mdc2eq t38;
            gm_f_dump_effects_4fqcm0g((void *)&t38, (void *)NULL, cx, NULL, t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t39 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t35, &t38);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    void * t40 = gm_l0;
    gm_b16_8 t41 = GM_LD(gm_b16_8, (((uint8_t *)t40) + 64));
    gm_l4 = t41;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t42 = gm_l5;
            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t44 = (t42 < t43);
            if (!t44) {
                goto gm_lb5;
            }
            {
                void * t45 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t47 = gm_l5;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l6), (((uint8_t *)t45) + (uintptr_t)t47 * 72), 72);
                        }
                        {
                            void * t48 = (void *)((uint8_t *)&F.l1);
                            void * t49 = (void *)((uint8_t *)&F.l6);
                            gm_tvul7d1mdc2eq t50;
                            gm_f_dump_clause_kje51q9((void *)&t50, (void *)NULL, cx, NULL, t49);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t51 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t48, &t50);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 237, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t52 = gm_l5;
            uint64_t r53; bool o54 = __builtin_add_overflow(t52, ((uint64_t)1ULL), &r53);
            uint64_t t55 = r53;
            gm_l5 = t55;
        }
    }
gm_lb5:;
    {
        gm_b16_8 t56;
        GM_ST(void *, (uint8_t *)&t56, (void *)(gm_sf3ii7gekd9ll));
        GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(12));
        gm_trqfvmjtt4sij t57 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t56, &t57);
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
inline __attribute__((aligned(4))) void gm_f_dump_if_3qo5nul(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_if_3qo5nul F;
    void * gm_l0; /* i */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_t08olq97rscn3 gm_l7; /* n */
    void * gm_l8; /* body */
    GM_STACK_CHECK(&F, 688u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t11;
        gm_f_list_ccsq5cl((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t11;
    }
    void * t12 = gm_l0;
    gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)t12));
    gm_l2 = t13;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t14 = gm_l3;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t19 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t17) + (uintptr_t)t19 * 72), 72);
                        }
                        {
                            gm_trqfvmjtt4sij t20;
                            gm_f_list_ccsq5cl((void *)&t20, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l5 = t20;
                        }
                        {
                            void * t21 = (void *)((uint8_t *)&F.l5);
                            void * t22 = (void *)((uint8_t *)&F.l4);
                            gm_tvul7d1mdc2eq t23;
                            gm_f_dump_cond_cu0s815((void *)&t23, (void *)NULL, cx, NULL, t22);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t24 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t21, &t23);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t25 = (void *)((uint8_t *)&F.l5);
                            void * t26 = (void *)(((uint8_t *)&F.l4) + 32);
                            gm_tvul7d1mdc2eq t27;
                            gm_f_dump_block_5utjqg0((void *)&t27, (void *)NULL, cx, NULL, t26);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t28 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t25, &t27);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t29 = (void *)((uint8_t *)&F.l1);
                            gm_b16_8 t30;
                            GM_ST(void *, (uint8_t *)&t30, (void *)(gm_s0jho24omhfui));
                            GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(6));
                            gm_tvul7d1mdc2eq t31;
                            gm_f_bnode_hu9fd4q((void *)&t31, (void *)NULL, cx, NULL, t30, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l5)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t32 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t29, &t31);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 523, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t33 = gm_l3;
            uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
            uint64_t t36 = r34;
            gm_l3 = t36;
        }
    }
gm_lb1:;
    void * t37 = gm_l0;
    {
        {
            uint8_t t38 = (uint8_t)(((((uint8_t *)t37) + 16))[48] != 0);
            if (t38) {
                goto gm_lb7;
            }
            goto gm_lb6;
        }
gm_lb7:;
        {
            uint8_t t39 = (uint8_t)(((((uint8_t *)t37) + 16))[48] != 0);
            if (!t39) {
                goto gm_lb8;
            }
            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t37) + 16) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)0ULL));
            if (!t41) {
                goto gm_lb8;
            }
            {
                memmove(((uint8_t *)&F.l6), ((((uint8_t *)t37) + 16) + 8), 40);
            }
            {
                void * t42 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t43;
                GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s9es2tos1bhfp));
                GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(4));
                void * t44 = (void *)((uint8_t *)&F.l6);
                gm_tvul7d1mdc2eq t45;
                gm_f_dump_block_5utjqg0((void *)&t45, (void *)NULL, cx, NULL, t44);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t46;
                gm_f_node1_gpsjtpc((void *)&t46, (void *)NULL, cx, NULL, t43, &t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t47 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t42, &t46);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb6;
        }
gm_lb8:;
        {
            uint8_t t48 = (uint8_t)(((((uint8_t *)t37) + 16))[48] != 0);
            if (!t48) {
                goto gm_lb9;
            }
            uint8_t t49 = GM_LD(uint8_t, ((((uint8_t *)t37) + 16) + 0));
            uint8_t t50 = (uint8_t)(t49 == ((uint8_t)1ULL));
            if (!t50) {
                goto gm_lb9;
            }
            {
                memmove(((uint8_t *)&gm_l7), ((((uint8_t *)t37) + 16) + 8), 32);
            }
            void * t51 = GM_LD(void *, (((((uint8_t *)t37) + 16) + 8) + 32));
            gm_l8 = t51;
            {
                void * t52 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t53;
                GM_ST(void *, (uint8_t *)&t53, (void *)(gm_sjjc564tiep5s));
                GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(12));
                gm_tvul7d1mdc2eq t54;
                gm_f_ident_sx_kd0v352((void *)&t54, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l7)));
                void * t55 = gm_l8;
                gm_tvul7d1mdc2eq t56;
                gm_f_dump_expr_l3bbdps((void *)&t56, (void *)NULL, cx, NULL, t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t57;
                gm_f_node2_b4qpqat((void *)&t57, (void *)NULL, cx, NULL, t53, &t54, &t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t58 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t52, &t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb6;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 529, 5);
    }
gm_lb6:;
    {
        gm_b16_8 t59;
        GM_ST(void *, (uint8_t *)&t59, (void *)(gm_sl9nvct67or45));
        GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(2));
        gm_trqfvmjtt4sij t60 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t59, &t60);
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
inline __attribute__((aligned(4))) void gm_f_dump_item_bs3lq5m(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_item_bs3lq5m F;
    void * gm_l0; /* item */
    gm_b16_8 gm_l2; /* vis */
    gm_b16_8 gm_l3; /* doc */
    void * gm_l6; /* h */
    void * gm_l8; /* e */
    GM_STACK_CHECK(&F, 726u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l9;
    gm_tvul7d1mdc2eq gm_l10;
    gm_b16_8 gm_l11;
    {
        gm_trqfvmjtt4sij t12;
        gm_f_list_ccsq5cl((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t12;
    }
    {
        {
            {
                void * t13 = gm_l0;
                gm_t9qkh0rsooc8d t14 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t13) + 56));
                gm_f_visibility_u2ipb12((void *)&gm_l9, t14);
            }
            uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l9))[16] != 0);
            if (!t15) {
                goto gm_lb2;
            }
            gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
            gm_l2 = t16;
            {
                void * t17 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t18 = gm_l2;
                gm_tvul7d1mdc2eq t19;
                GM_ST(uint8_t, (uint8_t *)&t19 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t19 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t19 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t19 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)0ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t19 + 8), t18);
                gm_b0_1 t20 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t17, &t19);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t21 = gm_l0;
            uint8_t t22 = (uint8_t)(((((uint8_t *)t21) + 16))[16] != 0);
            if (!t22) {
                goto gm_lb4;
            }
            gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)t21) + 16));
            gm_l3 = t23;
            {
                void * t24 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t25;
                GM_ST(void *, (uint8_t *)&t25, (void *)(gm_s8rsdirj4dmun));
                GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(3));
                gm_b16_8 t26 = gm_l3;
                gm_tvul7d1mdc2eq t27;
                gm_f_atom_of_bytes_dj32elq((void *)&t27, (void *)NULL, cx, NULL, t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t28;
                gm_f_node1_gpsjtpc((void *)&t28, (void *)NULL, cx, NULL, t25, &t27);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t29 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t24, &t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    void * t30 = (void *)((uint8_t *)&F.l1);
    void * t31 = gm_l0;
    gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 40));
    gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
    gm_b0_1 t34 = gm_f_push_attrs_a5l439c((void *)NULL, cx, NULL, t30, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t35 = (void *)((uint8_t *)&F.l1);
        void * t36 = gm_l0;
        {
            {
                uint8_t t37 = GM_LD(uint8_t, ((((uint8_t *)t36) + 64) + 0));
                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)0ULL));
                if (!t38) {
                    goto gm_lb6;
                }
                {
                    memmove(((uint8_t *)&F.l4), ((((uint8_t *)t36) + 64) + 8), 64);
                }
                {
                    void * t39 = (void *)((uint8_t *)&F.l4);
                    gm_f_dump_binding_b27qkdk((void *)&gm_l10, (void *)NULL, cx, NULL, t39);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb5;
            }
gm_lb6:;
            {
                uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t36) + 64) + 0));
                uint8_t t41 = (uint8_t)(t40 == ((uint8_t)1ULL));
                if (!t41) {
                    goto gm_lb7;
                }
                {
                    memmove(((uint8_t *)&F.l5), ((((uint8_t *)t36) + 64) + 8), 64);
                }
                {
                    void * t42 = (void *)((uint8_t *)&F.l5);
                    gm_f_dump_when_items_16tgm3i((void *)&gm_l10, (void *)NULL, cx, NULL, t42);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb5;
            }
gm_lb7:;
            {
                uint8_t t43 = GM_LD(uint8_t, ((((uint8_t *)t36) + 64) + 0));
                uint8_t t44 = (uint8_t)(t43 == ((uint8_t)2ULL));
                if (!t44) {
                    goto gm_lb8;
                }
                void * t45 = GM_LD(void *, ((((uint8_t *)t36) + 64) + 8));
                gm_l6 = t45;
                void * t46 = gm_l6;
                gm_f_dump_handler_decl_htmrmsf((void *)&gm_l10, (void *)NULL, cx, NULL, t46);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb5;
            }
gm_lb8:;
            {
                uint8_t t47 = GM_LD(uint8_t, ((((uint8_t *)t36) + 64) + 0));
                uint8_t t48 = (uint8_t)(t47 == ((uint8_t)3ULL));
                if (!t48) {
                    goto gm_lb9;
                }
                {
                    memmove(((uint8_t *)&F.l7), ((((uint8_t *)t36) + 64) + 8), 88);
                }
                uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 80));
                if (t49) {
                    gm_b16_8 t50;
                    GM_ST(void *, (uint8_t *)&t50, (void *)(gm_srfagufvviad7));
                    GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(5));
                    gm_l11 = t50;
                } else {
                    gm_b16_8 t51;
                    GM_ST(void *, (uint8_t *)&t51, (void *)(gm_s9r64t1166q1f));
                    GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(4));
                    gm_l11 = t51;
                }
                {
                    gm_b16_8 t52 = gm_l11;
                    gm_tvul7d1mdc2eq t53;
                    gm_f_str_lit_a2k13t3((void *)&t53, (void *)NULL, cx, NULL, &(*(gm_tibupt4dmcqai *)((uint8_t *)&F.l7)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t54 = (void *)(((uint8_t *)&F.l7) + 40);
                    gm_tvul7d1mdc2eq t55;
                    gm_f_dump_block_5utjqg0((void *)&t55, (void *)NULL, cx, NULL, t54);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_f_node2_b4qpqat((void *)&gm_l10, (void *)NULL, cx, NULL, t52, &t53, &t55);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb5;
            }
gm_lb9:;
            {
                uint8_t t56 = GM_LD(uint8_t, ((((uint8_t *)t36) + 64) + 0));
                uint8_t t57 = (uint8_t)(t56 == ((uint8_t)4ULL));
                if (!t57) {
                    goto gm_lb10;
                }
                void * t58 = GM_LD(void *, ((((uint8_t *)t36) + 64) + 8));
                gm_l8 = t58;
                {
                    gm_b16_8 t59;
                    GM_ST(void *, (uint8_t *)&t59, (void *)(gm_snas2pfnujj1i));
                    GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(14));
                    void * t60 = gm_l8;
                    gm_tvul7d1mdc2eq t61;
                    gm_f_dump_expr_l3bbdps((void *)&t61, (void *)NULL, cx, NULL, t60);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_f_node1_gpsjtpc((void *)&gm_l10, (void *)NULL, cx, NULL, t59, &t61);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb5;
            }
gm_lb10:;
            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 207, 12);
        }
gm_lb5:;
        gm_b0_1 t62 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t35, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l10)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t63;
        GM_ST(void *, (uint8_t *)&t63, (void *)(gm_srltb43nuabaq));
        GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(4));
        gm_trqfvmjtt4sij t64 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t63, &t64);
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
inline __attribute__((aligned(4))) void gm_f_dump_items_atcioo9(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_dump_items_atcioo9 F;
    gm_b16_8 gm_l0; /* label */
    gm_b16_8 gm_l1; /* items */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 273u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_ccsq5cl((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t7;
    }
    gm_b16_8 t8 = gm_l1;
    gm_l3 = t8;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l4;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t14 = gm_l4;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t12) + (uintptr_t)t14 * 160), 160);
                        }
                        {
                            void * t15 = (void *)((uint8_t *)&F.l2);
                            void * t16 = (void *)((uint8_t *)&F.l5);
                            gm_tvul7d1mdc2eq t17;
                            gm_f_dump_item_bs3lq5m((void *)&t17, (void *)NULL, cx, NULL, t16);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t18 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t15, &t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 219, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l4;
            uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)1ULL), &r20);
            uint64_t t22 = r20;
            gm_l4 = t22;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t23 = gm_l0;
        gm_trqfvmjtt4sij t24 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t23, &t24);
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
inline __attribute__((aligned(4))) void gm_f_dump_param_kr39os0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_param_kr39os0 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_t08olq97rscn3 gm_l4; /* n */
    void * gm_l6; /* t */
    void * gm_l7; /* d */
    GM_STACK_CHECK(&F, 749u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t11;
        gm_f_list_ccsq5cl((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t11;
    }
    void * t12 = gm_l0;
    gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)t12));
    gm_l2 = t13;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t14 = gm_l3;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t19 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&gm_l4), (((uint8_t *)t17) + (uintptr_t)t19 * 32), 32);
                        }
                        {
                            void * t20 = (void *)((uint8_t *)&F.l1);
                            gm_tvul7d1mdc2eq t21;
                            gm_f_ident_sx_kd0v352((void *)&t21, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l4)));
                            gm_b0_1 t22 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t20, &t21);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 551, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t23 = gm_l3;
            uint64_t r24; bool o25 = __builtin_add_overflow(t23, ((uint64_t)1ULL), &r24);
            uint64_t t26 = r24;
            gm_l3 = t26;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t27;
        gm_f_list_ccsq5cl((void *)&t27, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t27;
    }
    {
        void * t28 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t29;
        GM_ST(void *, (uint8_t *)&t29, (void *)(gm_sm56lhobvb6g5));
        GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(5));
        gm_tvul7d1mdc2eq t30;
        gm_f_node_dm1r8dn((void *)&t30, (void *)NULL, cx, NULL, t29, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t31 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t28, &t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t32 = gm_l0;
    uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)t32) + 16));
    if (t33) {
        void * t34 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t35;
        GM_ST(void *, (uint8_t *)&t35, (void *)(gm_ssqg2h6hrn099));
        GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(8));
        gm_tvul7d1mdc2eq t36;
        GM_ST(uint8_t, (uint8_t *)&t36 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t36 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t36 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t36 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t36 + 8), t35);
        gm_b0_1 t37 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t34, &t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t38 = gm_l0;
    uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)t38) + 17));
    if (t39) {
        void * t40 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t41;
        GM_ST(void *, (uint8_t *)&t41, (void *)(gm_sm8si2u0a1u17));
        GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(4));
        gm_tvul7d1mdc2eq t42;
        GM_ST(uint8_t, (uint8_t *)&t42 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t42 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t42 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t42 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t42 + 8), t41);
        gm_b0_1 t43 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t40, &t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            void * t44 = gm_l0;
            uint8_t t45 = (uint8_t)(GM_LD(void *, (((uint8_t *)t44) + 24)) != 0);
            if (!t45) {
                goto gm_lb7;
            }
            void * t46 = GM_LD(void *, (((uint8_t *)t44) + 24));
            gm_l6 = t46;
            {
                void * t47 = (void *)((uint8_t *)&F.l5);
                gm_b16_8 t48;
                GM_ST(void *, (uint8_t *)&t48, (void *)(gm_sqbhgmmp8kn4m));
                GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(2));
                void * t49 = gm_l6;
                gm_tvul7d1mdc2eq t50;
                gm_f_dump_expr_l3bbdps((void *)&t50, (void *)NULL, cx, NULL, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t51;
                gm_f_node1_gpsjtpc((void *)&t51, (void *)NULL, cx, NULL, t48, &t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t52 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t47, &t51);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    {
        {
            void * t53 = gm_l0;
            uint8_t t54 = (uint8_t)(GM_LD(void *, (((uint8_t *)t53) + 32)) != 0);
            if (!t54) {
                goto gm_lb9;
            }
            void * t55 = GM_LD(void *, (((uint8_t *)t53) + 32));
            gm_l7 = t55;
            {
                void * t56 = (void *)((uint8_t *)&F.l5);
                gm_b16_8 t57;
                GM_ST(void *, (uint8_t *)&t57, (void *)(gm_ses9qtp6kdd22));
                GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(7));
                void * t58 = gm_l7;
                gm_tvul7d1mdc2eq t59;
                gm_f_dump_expr_l3bbdps((void *)&t59, (void *)NULL, cx, NULL, t58);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t60;
                gm_f_node1_gpsjtpc((void *)&t60, (void *)NULL, cx, NULL, t57, &t59);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t61 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t56, &t60);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    {
        gm_b16_8 t62;
        GM_ST(void *, (uint8_t *)&t62, (void *)(gm_skissj10nclhr));
        GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(5));
        gm_trqfvmjtt4sij t63 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t62, &t63);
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
inline __attribute__((aligned(4))) void gm_f_dump_params_vfgaabj(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_dump_params_vfgaabj F;
    gm_b16_8 gm_l0; /* params */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 257u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_ccsq5cl((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t7;
    }
    gm_b16_8 t8 = gm_l0;
    gm_l2 = t8;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t14 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t12) + (uintptr_t)t14 * 56), 56);
                        }
                        {
                            void * t15 = (void *)((uint8_t *)&F.l1);
                            void * t16 = (void *)((uint8_t *)&F.l4);
                            gm_tvul7d1mdc2eq t17;
                            gm_f_dump_param_kr39os0((void *)&t17, (void *)NULL, cx, NULL, t16);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t18 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t15, &t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 563, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l3;
            uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)1ULL), &r20);
            uint64_t t22 = r20;
            gm_l3 = t22;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t23;
        GM_ST(void *, (uint8_t *)&t23, (void *)(gm_sfkmkcagsnqnb));
        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(6));
        gm_trqfvmjtt4sij t24 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t23, &t24);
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
inline __attribute__((aligned(4))) void gm_f_dump_pat_arg_ai8l7kq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_pat_arg_ai8l7kq F;
    void * gm_l0; /* a */
    gm_t08olq97rscn3 gm_l1; /* n */
    GM_STACK_CHECK(&F, 161u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            {
                void * t4 = gm_l0;
                uint8_t t5 = (uint8_t)((((uint8_t *)t4))[32] != 0);
                if (!t5) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&gm_l1), ((uint8_t *)t4), 32);
            }
            {
                gm_b16_8 t6;
                GM_ST(void *, (uint8_t *)&t6, (void *)(gm_s19ndlkgdtviu));
                GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(5));
                gm_tvul7d1mdc2eq t7;
                gm_f_ident_sx_kd0v352((void *)&t7, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l1)));
                void * t8 = gm_l0;
                void * t9 = (void *)(((uint8_t *)t8) + 40);
                gm_tvul7d1mdc2eq t10;
                gm_f_dump_pattern_q6u5c24((void *)&t10, (void *)NULL, cx, NULL, t9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node2_b4qpqat((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t6, &t7, &t10);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t11 = gm_l0;
    void * t12 = (void *)(((uint8_t *)t11) + 40);
    gm_f_dump_pattern_q6u5c24((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t12);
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
__attribute__((aligned(4))) void gm_f_dump_pattern_q6u5c24(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_pattern_q6u5c24 F;
    void * gm_l0; /* p */
    gm_t08olq97rscn3 gm_l2; /* id */
    void * gm_l3; /* e */
    void * gm_l4; /* lo */
    void * gm_l5; /* hi */
    uint8_t gm_l6; /* inclusive */
    void * gm_l7; /* inner */
    void * gm_l8; /* inner */
    void * gm_l9; /* inner */
    gm_tagc77imt2chm gm_l10; /* pp */
    gm_b16_8 gm_l11; /* xs */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    gm_b16_8 gm_l16; /* args */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    GM_STACK_CHECK(&F, 1394u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l20;
    {
        gm_trqfvmjtt4sij t25;
        gm_f_list_ccsq5cl((void *)&t25, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t25;
    }
    void * t26 = gm_l0;
    {
        {
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)0ULL));
            if (!t28) {
                goto gm_lb2;
            }
            gm_b16_8 t29;
            GM_ST(void *, (uint8_t *)&t29, (void *)(gm_s3brj349ts8fs));
            GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 0), ((uint8_t)0ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 8), t29);
            goto gm_fdone;
        }
gm_lb2:;
        {
            uint8_t t30 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)1ULL));
            if (!t31) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&gm_l2), ((((uint8_t *)t26) + 8) + 8), 32);
            }
            {
                gm_b16_8 t32;
                GM_ST(void *, (uint8_t *)&t32, (void *)(gm_shmknkannurll));
                GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(4));
                gm_tvul7d1mdc2eq t33;
                gm_f_ident_sx_kd0v352((void *)&t33, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l2)));
                gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t32, &t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb3:;
        {
            uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)2ULL));
            if (!t35) {
                goto gm_lb4;
            }
            void * t36 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l3 = t36;
            {
                gm_b16_8 t37;
                GM_ST(void *, (uint8_t *)&t37, (void *)(gm_shs3nem6t7u8g));
                GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(3));
                void * t38 = gm_l3;
                gm_tvul7d1mdc2eq t39;
                gm_f_dump_expr_l3bbdps((void *)&t39, (void *)NULL, cx, NULL, t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t37, &t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb4:;
        {
            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)3ULL));
            if (!t41) {
                goto gm_lb5;
            }
            gm_b16_8 t42;
            GM_ST(void *, (uint8_t *)&t42, (void *)(gm_suctgno4l10a5));
            GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 0), ((uint8_t)0ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 8), t42);
            goto gm_fdone;
        }
gm_lb5:;
        {
            uint8_t t43 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)4ULL));
            if (!t44) {
                goto gm_lb6;
            }
            void * t45 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l4 = t45;
            void * t46 = GM_LD(void *, (((((uint8_t *)t26) + 8) + 8) + 8));
            gm_l5 = t46;
            uint8_t t47 = GM_LD(uint8_t, (((((uint8_t *)t26) + 8) + 8) + 16));
            gm_l6 = t47;
            {
                void * t48 = (void *)((uint8_t *)&F.l1);
                void * t49 = gm_l4;
                gm_tvul7d1mdc2eq t50;
                gm_f_dump_expr_l3bbdps((void *)&t50, (void *)NULL, cx, NULL, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t51 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t48, &t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t52 = (void *)((uint8_t *)&F.l1);
                void * t53 = gm_l5;
                gm_tvul7d1mdc2eq t54;
                gm_f_dump_expr_l3bbdps((void *)&t54, (void *)NULL, cx, NULL, t53);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t55 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t52, &t54);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t56 = gm_l6;
            if (t56) {
                void * t57 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t58;
                GM_ST(void *, (uint8_t *)&t58, (void *)(gm_s3ia9jm7npe6t));
                GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(9));
                gm_tvul7d1mdc2eq t59;
                GM_ST(uint8_t, (uint8_t *)&t59 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t59 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t59 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t59 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)0ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t59 + 8), t58);
                gm_b0_1 t60 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t57, &t59);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t61;
                GM_ST(void *, (uint8_t *)&t61, (void *)(gm_sl4ns6hobicht));
                GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(5));
                gm_trqfvmjtt4sij t62 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t61, &t62);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb6:;
        {
            uint8_t t63 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t64 = (uint8_t)(t63 == ((uint8_t)5ULL));
            if (!t64) {
                goto gm_lb7;
            }
            void * t65 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l7 = t65;
            {
                gm_b16_8 t66;
                GM_ST(void *, (uint8_t *)&t66, (void *)(gm_shhr1hlq1ethc));
                GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(3));
                void * t67 = gm_l7;
                gm_tvul7d1mdc2eq t68;
                gm_f_dump_pattern_q6u5c24((void *)&t68, (void *)NULL, cx, NULL, t67);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t66, &t68);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb7:;
        {
            uint8_t t69 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t70 = (uint8_t)(t69 == ((uint8_t)6ULL));
            if (!t70) {
                goto gm_lb8;
            }
            void * t71 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l8 = t71;
            {
                gm_b16_8 t72;
                GM_ST(void *, (uint8_t *)&t72, (void *)(gm_s7oshd2r65q05));
                GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(7));
                void * t73 = gm_l8;
                gm_tvul7d1mdc2eq t74;
                gm_f_dump_pattern_q6u5c24((void *)&t74, (void *)NULL, cx, NULL, t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t72, &t74);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb8:;
        {
            uint8_t t75 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t76 = (uint8_t)(t75 == ((uint8_t)7ULL));
            if (!t76) {
                goto gm_lb9;
            }
            void * t77 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l9 = t77;
            {
                gm_b16_8 t78;
                GM_ST(void *, (uint8_t *)&t78, (void *)(gm_sm9i8cvoma5i7));
                GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(7));
                void * t79 = gm_l9;
                gm_tvul7d1mdc2eq t80;
                gm_f_dump_pattern_q6u5c24((void *)&t80, (void *)NULL, cx, NULL, t79);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t78, &t80);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb9:;
        {
            uint8_t t81 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t82 = (uint8_t)(t81 == ((uint8_t)8ULL));
            if (!t82) {
                goto gm_lb10;
            }
            {
                memmove(((uint8_t *)&gm_l10), ((((uint8_t *)t26) + 8) + 8), 32);
            }
            {
                void * t83 = (void *)((uint8_t *)&F.l1);
                void * t84 = GM_LD(void *, ((uint8_t *)&gm_l10));
                gm_tvul7d1mdc2eq t85;
                gm_f_dump_expr_l3bbdps((void *)&t85, (void *)NULL, cx, NULL, t84);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t86 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t83, &t85);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t87 = (uint8_t)(((((uint8_t *)&gm_l10) + 8))[16] != 0);
                    if (!t87) {
                        goto gm_lb12;
                    }
                    gm_b16_8 t88 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
                    gm_l11 = t88;
                    {
                        gm_trqfvmjtt4sij t89;
                        gm_f_list_ccsq5cl((void *)&t89, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l12 = t89;
                    }
                    gm_b16_8 t90 = gm_l11;
                    gm_l13 = t90;
                    gm_l14 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t91 = gm_l14;
                            uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                            uint8_t t93 = (t91 < t92);
                            if (!t93) {
                                goto gm_lb13;
                            }
                            {
                                void * t94 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint64_t t96 = gm_l14;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l15), (((uint8_t *)t94) + (uintptr_t)t96 * 120), 120);
                                        }
                                        {
                                            void * t97 = (void *)((uint8_t *)&F.l12);
                                            void * t98 = (void *)((uint8_t *)&F.l15);
                                            gm_tvul7d1mdc2eq t99;
                                            gm_f_dump_pat_arg_ai8l7kq((void *)&t99, (void *)NULL, cx, NULL, t98);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t100 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t97, &t99);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb16;
                                    }
gm_lb17:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 724, 17);
                                }
gm_lb16:;
                            }
gm_lb15:;
                            uint64_t t101 = gm_l14;
                            uint64_t r102; bool o103 = __builtin_add_overflow(t101, ((uint64_t)1ULL), &r102);
                            uint64_t t104 = r102;
                            gm_l14 = t104;
                        }
                    }
gm_lb13:;
                    {
                        void * t105 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t106;
                        GM_ST(void *, (uint8_t *)&t106, (void *)(gm_s20t5qopq8n9u));
                        GM_ST(uintptr_t, (uint8_t *)&t106 + 8, (uintptr_t)(4));
                        gm_tvul7d1mdc2eq t107;
                        gm_f_node_dm1r8dn((void *)&t107, (void *)NULL, cx, NULL, t106, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l12)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t108 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t105, &t107);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb11;
                }
gm_lb12:;
            }
gm_lb11:;
            {
                gm_b16_8 t109;
                GM_ST(void *, (uint8_t *)&t109, (void *)(gm_smimi08sfrg0n));
                GM_ST(uintptr_t, (uint8_t *)&t109 + 8, (uintptr_t)(4));
                gm_trqfvmjtt4sij t110 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t109, &t110);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb10:;
        {
            uint8_t t111 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t112 = (uint8_t)(t111 == ((uint8_t)9ULL));
            if (!t112) {
                goto gm_lb18;
            }
            gm_b16_8 t113 = GM_LD(gm_b16_8, ((((uint8_t *)t26) + 8) + 8));
            gm_l16 = t113;
            gm_b16_8 t114 = gm_l16;
            gm_l17 = t114;
            gm_l18 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t115 = gm_l18;
                    uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                    uint8_t t117 = (t115 < t116);
                    if (!t117) {
                        goto gm_lb19;
                    }
                    {
                        void * t118 = GM_LD(void *, ((uint8_t *)&gm_l17));
                        uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                        uint64_t t120 = gm_l18;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l19), (((uint8_t *)t118) + (uintptr_t)t120 * 120), 120);
                                }
                                {
                                    void * t121 = (void *)((uint8_t *)&F.l1);
                                    void * t122 = (void *)((uint8_t *)&F.l19);
                                    gm_tvul7d1mdc2eq t123;
                                    gm_f_dump_pat_arg_ai8l7kq((void *)&t123, (void *)NULL, cx, NULL, t122);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t124 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t121, &t123);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb22;
                            }
gm_lb23:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 730, 13);
                        }
gm_lb22:;
                    }
gm_lb21:;
                    uint64_t t125 = gm_l18;
                    uint64_t r126; bool o127 = __builtin_add_overflow(t125, ((uint64_t)1ULL), &r126);
                    uint64_t t128 = r126;
                    gm_l18 = t128;
                }
            }
gm_lb19:;
            {
                gm_b16_8 t129;
                GM_ST(void *, (uint8_t *)&t129, (void *)(gm_sk83con0mdsfe));
                GM_ST(uintptr_t, (uint8_t *)&t129 + 8, (uintptr_t)(5));
                gm_trqfvmjtt4sij t130 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t129, &t130);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb18:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 706, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l20), 32);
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
__attribute__((aligned(4))) void gm_f_dump_stmt_tfqg5dm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_stmt_tfqg5dm F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* attrs */
    gm_b16_8 gm_l4; /* places */
    gm_tjsp7bhdn2e8j gm_l5; /* op */
    void * gm_l6; /* value */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    void * gm_l12; /* e */
    uint8_t gm_l13; /* is_err */
    void * gm_l14; /* body */
    void * gm_l15; /* w */
    gm_t08olq97rscn3 gm_l18; /* l */
    void * gm_l20; /* value */
    void * gm_l21; /* fallback */
    GM_STACK_CHECK(&F, 1607u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l24;
    gm_b16_8 gm_l25;
    void * t18 = gm_l0;
    {
        {
            uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)0ULL));
            if (!t20) {
                goto gm_lb2;
            }
            gm_b16_8 t21 = GM_LD(gm_b16_8, ((((uint8_t *)t18) + 8) + 8));
            gm_l1 = t21;
            {
                memmove(((uint8_t *)&F.l2), (((((uint8_t *)t18) + 8) + 8) + 16), 64);
            }
            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
            if (t23) {
                void * t24 = (void *)((uint8_t *)&F.l2);
                gm_f_dump_binding_b27qkdk((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t24);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
            {
                gm_trqfvmjtt4sij t25;
                gm_f_list_ccsq5cl((void *)&t25, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l3 = t25;
            }
            void * t26 = (void *)((uint8_t *)&F.l3);
            gm_b16_8 t27 = gm_l1;
            gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
            gm_b0_1 t29 = gm_f_push_attrs_a5l439c((void *)NULL, cx, NULL, t26, t28);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t30 = (void *)((uint8_t *)&F.l3);
                void * t31 = (void *)((uint8_t *)&F.l2);
                gm_tvul7d1mdc2eq t32;
                gm_f_dump_binding_b27qkdk((void *)&t32, (void *)NULL, cx, NULL, t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t33 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t30, &t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t34;
                GM_ST(void *, (uint8_t *)&t34, (void *)(gm_spl4qnmq2arsc));
                GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(12));
                gm_trqfvmjtt4sij t35 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
                gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t34, &t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb2:;
        {
            uint8_t t36 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)1ULL));
            if (!t37) {
                goto gm_lb3;
            }
            gm_b16_8 t38 = GM_LD(gm_b16_8, ((((uint8_t *)t18) + 8) + 8));
            gm_l4 = t38;
            gm_tjsp7bhdn2e8j t39 = GM_LD(gm_tjsp7bhdn2e8j, (((((uint8_t *)t18) + 8) + 8) + 16));
            gm_l5 = t39;
            void * t40 = GM_LD(void *, (((((uint8_t *)t18) + 8) + 8) + 24));
            gm_l6 = t40;
            {
                gm_trqfvmjtt4sij t41;
                gm_f_list_ccsq5cl((void *)&t41, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l7 = t41;
            }
            gm_b16_8 t42 = gm_l4;
            gm_l8 = t42;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t43 = gm_l9;
                    uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t45 = (t43 < t44);
                    if (!t45) {
                        goto gm_lb4;
                    }
                    {
                        void * t46 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t48 = gm_l9;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l10), (((uint8_t *)t46) + (uintptr_t)t48 * 96), 96);
                                }
                                {
                                    void * t49 = (void *)((uint8_t *)&F.l7);
                                    void * t50 = (void *)((uint8_t *)&F.l10);
                                    gm_tvul7d1mdc2eq t51;
                                    gm_f_dump_expr_l3bbdps((void *)&t51, (void *)NULL, cx, NULL, t50);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t52 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t49, &t51);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb7;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 291, 13);
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint64_t t53 = gm_l9;
                    uint64_t r54; bool o55 = __builtin_add_overflow(t53, ((uint64_t)1ULL), &r54);
                    uint64_t t56 = r54;
                    gm_l9 = t56;
                }
            }
gm_lb4:;
            {
                gm_trqfvmjtt4sij t57;
                gm_f_list_ccsq5cl((void *)&t57, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l11 = t57;
            }
            {
                void * t58 = (void *)((uint8_t *)&F.l11);
                gm_tjsp7bhdn2e8j t59 = gm_l5;
                gm_b16_8 t60 = gm_f_assign_op_name_8crhefq((void *)NULL, cx, NULL, t59);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t61;
                GM_ST(uint8_t, (uint8_t *)&t61 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t61 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t61 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t61 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)0ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t61 + 8), t60);
                gm_b0_1 t62 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t58, &t61);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t63 = (void *)((uint8_t *)&F.l11);
                gm_b16_8 t64;
                GM_ST(void *, (uint8_t *)&t64, (void *)(gm_s0l81imssm78p));
                GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(6));
                gm_tvul7d1mdc2eq t65;
                gm_f_node_dm1r8dn((void *)&t65, (void *)NULL, cx, NULL, t64, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l7)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t66 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t63, &t65);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t67 = (void *)((uint8_t *)&F.l11);
                void * t68 = gm_l6;
                gm_tvul7d1mdc2eq t69;
                gm_f_dump_expr_l3bbdps((void *)&t69, (void *)NULL, cx, NULL, t68);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t70 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t67, &t69);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t71;
                GM_ST(void *, (uint8_t *)&t71, (void *)(gm_sugq7dl55ocon));
                GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(6));
                gm_trqfvmjtt4sij t72 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l11));
                gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t71, &t72);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb3:;
        {
            uint8_t t73 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t74 = (uint8_t)(t73 == ((uint8_t)2ULL));
            if (!t74) {
                goto gm_lb9;
            }
            void * t75 = GM_LD(void *, ((((uint8_t *)t18) + 8) + 8));
            gm_l12 = t75;
            {
                gm_b16_8 t76;
                GM_ST(void *, (uint8_t *)&t76, (void *)(gm_sk5s72mtujop8));
                GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(4));
                void * t77 = gm_l12;
                gm_tvul7d1mdc2eq t78;
                gm_f_dump_expr_l3bbdps((void *)&t78, (void *)NULL, cx, NULL, t77);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t76, &t78);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb9:;
        {
            uint8_t t79 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t80 = (uint8_t)(t79 == ((uint8_t)3ULL));
            if (!t80) {
                goto gm_lb10;
            }
            uint8_t t81 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 8));
            gm_l13 = t81;
            void * t82 = GM_LD(void *, (((((uint8_t *)t18) + 8) + 8) + 8));
            gm_l14 = t82;
            uint8_t t83 = gm_l13;
            if (t83) {
                gm_b16_8 t84;
                GM_ST(void *, (uint8_t *)&t84, (void *)(gm_ser8ip7vtbv6c));
                GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(8));
                gm_l25 = t84;
            } else {
                gm_b16_8 t85;
                GM_ST(void *, (uint8_t *)&t85, (void *)(gm_sllcm1pqagh28));
                GM_ST(uintptr_t, (uint8_t *)&t85 + 8, (uintptr_t)(5));
                gm_l25 = t85;
            }
            {
                gm_b16_8 t86 = gm_l25;
                void * t87 = gm_l14;
                gm_tvul7d1mdc2eq t88;
                gm_f_dump_stmt_tfqg5dm((void *)&t88, (void *)NULL, cx, NULL, t87);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t86, &t88);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb10:;
        {
            uint8_t t89 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t90 = (uint8_t)(t89 == ((uint8_t)4ULL));
            if (!t90) {
                goto gm_lb11;
            }
            void * t91 = GM_LD(void *, ((((uint8_t *)t18) + 8) + 8));
            gm_l15 = t91;
            void * t92 = gm_l15;
            gm_f_dump_when_stmt_hdq14ev((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t92);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
        }
gm_lb11:;
        {
            uint8_t t93 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t94 = (uint8_t)(t93 == ((uint8_t)5ULL));
            if (!t94) {
                goto gm_lb12;
            }
            {
                memmove(((uint8_t *)&F.l16), ((((uint8_t *)t18) + 8) + 8), 112);
            }
            {
                gm_trqfvmjtt4sij t95;
                gm_f_list_ccsq5cl((void *)&t95, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l17 = t95;
            }
            {
                {
                    uint8_t t96 = (uint8_t)((((uint8_t *)&F.l16))[32] != 0);
                    if (!t96) {
                        goto gm_lb14;
                    }
                    {
                        memmove(((uint8_t *)&gm_l18), ((uint8_t *)&F.l16), 32);
                    }
                    {
                        void * t97 = (void *)((uint8_t *)&F.l17);
                        gm_b16_8 t98;
                        GM_ST(void *, (uint8_t *)&t98, (void *)(gm_su137hja0ebcd));
                        GM_ST(uintptr_t, (uint8_t *)&t98 + 8, (uintptr_t)(5));
                        gm_tvul7d1mdc2eq t99;
                        gm_f_ident_sx_kd0v352((void *)&t99, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l18)));
                        gm_tvul7d1mdc2eq t100;
                        gm_f_node1_gpsjtpc((void *)&t100, (void *)NULL, cx, NULL, t98, &t99);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t101 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t97, &t100);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb13;
                }
gm_lb14:;
            }
gm_lb13:;
            {
                void * t102 = (void *)((uint8_t *)&F.l17);
                void * t103 = (void *)(((uint8_t *)&F.l16) + 40);
                gm_tvul7d1mdc2eq t104;
                gm_f_dump_cond_cu0s815((void *)&t104, (void *)NULL, cx, NULL, t103);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t105 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t102, &t104);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t106 = (void *)((uint8_t *)&F.l17);
                void * t107 = (void *)(((uint8_t *)&F.l16) + 72);
                gm_tvul7d1mdc2eq t108;
                gm_f_dump_block_5utjqg0((void *)&t108, (void *)NULL, cx, NULL, t107);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t109 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t106, &t108);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t110;
                GM_ST(void *, (uint8_t *)&t110, (void *)(gm_s5rv6umk4akl0));
                GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(5));
                gm_trqfvmjtt4sij t111 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l17));
                gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t110, &t111);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb12:;
        {
            uint8_t t112 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t113 = (uint8_t)(t112 == ((uint8_t)6ULL));
            if (!t113) {
                goto gm_lb15;
            }
            {
                memmove(((uint8_t *)&F.l19), ((((uint8_t *)t18) + 8) + 8), 64);
            }
            void * t114 = GM_LD(void *, (((((uint8_t *)t18) + 8) + 8) + 64));
            gm_l20 = t114;
            void * t115 = GM_LD(void *, (((((uint8_t *)t18) + 8) + 8) + 72));
            gm_l21 = t115;
            {
                gm_trqfvmjtt4sij t116;
                gm_f_list_ccsq5cl((void *)&t116, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l22 = t116;
            }
            {
                void * t117 = (void *)((uint8_t *)&F.l22);
                void * t118 = (void *)((uint8_t *)&F.l19);
                gm_tvul7d1mdc2eq t119;
                gm_f_dump_pattern_q6u5c24((void *)&t119, (void *)NULL, cx, NULL, t118);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t120 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t117, &t119);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t121 = (void *)((uint8_t *)&F.l22);
                void * t122 = gm_l20;
                gm_tvul7d1mdc2eq t123;
                gm_f_dump_expr_l3bbdps((void *)&t123, (void *)NULL, cx, NULL, t122);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t124 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t121, &t123);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t125 = (void *)((uint8_t *)&F.l22);
                void * t126 = gm_l21;
                gm_tvul7d1mdc2eq t127;
                gm_f_dump_expr_l3bbdps((void *)&t127, (void *)NULL, cx, NULL, t126);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t128 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t125, &t127);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t129;
                GM_ST(void *, (uint8_t *)&t129, (void *)(gm_s283bs8hsleb3));
                GM_ST(uintptr_t, (uint8_t *)&t129 + 8, (uintptr_t)(8));
                gm_trqfvmjtt4sij t130 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l22));
                gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t129, &t130);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb15:;
        {
            uint8_t t131 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t132 = (uint8_t)(t131 == ((uint8_t)7ULL));
            if (!t132) {
                goto gm_lb16;
            }
            {
                memmove(((uint8_t *)&F.l23), ((((uint8_t *)t18) + 8) + 8), 40);
            }
            {
                void * t133 = (void *)((uint8_t *)&F.l23);
                gm_f_dump_block_5utjqg0((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t133);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb16:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 281, 5);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l24), 32);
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
inline __attribute__((aligned(4))) void gm_f_dump_struct_lit_n9dqlnm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_struct_lit_n9dqlnm F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l2; /* p */
    gm_tvul7d1mdc2eq gm_l3; /* w */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 491u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4eh5qkgoio6s gm_l7;
    {
        gm_trqfvmjtt4sij t11;
        gm_f_list_ccsq5cl((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t11;
    }
    {
        {
            void * t12 = gm_l0;
            uint8_t t13 = (uint8_t)((((uint8_t *)t12))[16] != 0);
            if (!t13) {
                goto gm_lb2;
            }
            gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)t12));
            gm_l2 = t14;
            void * t15 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t16 = gm_l2;
            gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
            gm_tvul7d1mdc2eq t18;
            gm_f_dump_params_vfgaabj((void *)&t18, (void *)NULL, cx, NULL, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t19 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t15, &t18);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            {
                void * t20 = gm_l0;
                gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)t20) + 24));
                gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
                gm_f_dump_constraints_68aa75n((void *)&gm_l7, (void *)NULL, cx, NULL, t22);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t23 = (uint8_t)((((uint8_t *)&gm_l7))[32] != 0);
            if (!t23) {
                goto gm_lb4;
            }
            {
                memmove(((uint8_t *)&gm_l3), ((uint8_t *)&gm_l7), 32);
            }
            {
                void * t24 = (void *)((uint8_t *)&F.l1);
                gm_b0_1 t25 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t24, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l3)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    void * t26 = gm_l0;
    gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)t26) + 40));
    gm_l4 = t27;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t28 = gm_l5;
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t30 = (t28 < t29);
            if (!t30) {
                goto gm_lb5;
            }
            {
                void * t31 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t33 = gm_l5;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l6), (((uint8_t *)t31) + (uintptr_t)t33 * 80), 80);
                        }
                        {
                            void * t34 = (void *)((uint8_t *)&F.l1);
                            void * t35 = (void *)((uint8_t *)&F.l6);
                            gm_tvul7d1mdc2eq t36;
                            gm_f_dump_struct_member_q034tdn((void *)&t36, (void *)NULL, cx, NULL, t35);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t37 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t34, &t36);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 598, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t38 = gm_l5;
            uint64_t r39; bool o40 = __builtin_add_overflow(t38, ((uint64_t)1ULL), &r39);
            uint64_t t41 = r39;
            gm_l5 = t41;
        }
    }
gm_lb5:;
    {
        gm_b16_8 t42;
        GM_ST(void *, (uint8_t *)&t42, (void *)(gm_sc49g68j2cekh));
        GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(6));
        gm_trqfvmjtt4sij t43 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t42, &t43);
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
__attribute__((aligned(4))) void gm_f_dump_struct_member_q034tdn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_struct_member_q034tdn F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l3; /* vis */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_t08olq97rscn3 gm_l7; /* n */
    void * gm_l8; /* d */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_b16_8 gm_l14; /* members */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    GM_STACK_CHECK(&F, 1404u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l19;
    gm_th2lqbo77pvsc gm_l20;
    {
        gm_trqfvmjtt4sij t26;
        gm_f_list_ccsq5cl((void *)&t26, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t26;
    }
    void * t27 = gm_l0;
    {
        {
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t27) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)0ULL));
            if (!t29) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), (((uint8_t *)t27) + 8), 72);
            }
            void * t30 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
            gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
            gm_b0_1 t33 = gm_f_push_attrs_a5l439c((void *)NULL, cx, NULL, t30, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    {
                        gm_t9qkh0rsooc8d t34 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 16));
                        gm_f_visibility_u2ipb12((void *)&gm_l20, t34);
                    }
                    uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l20))[16] != 0);
                    if (!t35) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
                    gm_l3 = t36;
                    {
                        void * t37 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t38 = gm_l3;
                        gm_tvul7d1mdc2eq t39;
                        GM_ST(uint8_t, (uint8_t *)&t39 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t39 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t39 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t39 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 8), t38);
                        gm_b0_1 t40 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t37, &t39);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 17));
            if (t41) {
                void * t42 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t43;
                GM_ST(void *, (uint8_t *)&t43, (void *)(gm_smu48daue2qai));
                GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(5));
                gm_tvul7d1mdc2eq t44;
                GM_ST(uint8_t, (uint8_t *)&t44 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t44 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t44 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t44 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)0ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t44 + 8), t43);
                gm_b0_1 t45 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t42, &t44);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_trqfvmjtt4sij t46;
                gm_f_list_ccsq5cl((void *)&t46, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l4 = t46;
            }
            gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 24));
            gm_l5 = t47;
            gm_l6 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t48 = gm_l6;
                    uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t50 = (t48 < t49);
                    if (!t50) {
                        goto gm_lb5;
                    }
                    {
                        void * t51 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t53 = gm_l6;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&gm_l7), (((uint8_t *)t51) + (uintptr_t)t53 * 32), 32);
                                }
                                {
                                    void * t54 = (void *)((uint8_t *)&F.l4);
                                    gm_tvul7d1mdc2eq t55;
                                    gm_f_ident_sx_kd0v352((void *)&t55, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l7)));
                                    gm_b0_1 t56 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t54, &t55);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 610, 13);
                        }
gm_lb8:;
                    }
gm_lb7:;
                    uint64_t t57 = gm_l6;
                    uint64_t r58; bool o59 = __builtin_add_overflow(t57, ((uint64_t)1ULL), &r58);
                    uint64_t t60 = r58;
                    gm_l6 = t60;
                }
            }
gm_lb5:;
            {
                void * t61 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t62;
                GM_ST(void *, (uint8_t *)&t62, (void *)(gm_sm56lhobvb6g5));
                GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(5));
                gm_tvul7d1mdc2eq t63;
                gm_f_node_dm1r8dn((void *)&t63, (void *)NULL, cx, NULL, t62, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l4)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t64 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t61, &t63);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t65 = (void *)((uint8_t *)&F.l1);
                void * t66 = GM_LD(void *, (((uint8_t *)&F.l2) + 40));
                gm_tvul7d1mdc2eq t67;
                gm_f_dump_expr_l3bbdps((void *)&t67, (void *)NULL, cx, NULL, t66);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t68 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t65, &t67);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t69 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l2) + 48)) != 0);
                    if (!t69) {
                        goto gm_lb11;
                    }
                    void * t70 = GM_LD(void *, (((uint8_t *)&F.l2) + 48));
                    gm_l8 = t70;
                    {
                        void * t71 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t72;
                        GM_ST(void *, (uint8_t *)&t72, (void *)(gm_ses9qtp6kdd22));
                        GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(7));
                        void * t73 = gm_l8;
                        gm_tvul7d1mdc2eq t74;
                        gm_f_dump_expr_l3bbdps((void *)&t74, (void *)NULL, cx, NULL, t73);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tvul7d1mdc2eq t75;
                        gm_f_node1_gpsjtpc((void *)&t75, (void *)NULL, cx, NULL, t72, &t74);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t76 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t71, &t75);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb10;
                }
gm_lb11:;
            }
gm_lb10:;
            {
                gm_b16_8 t77;
                GM_ST(void *, (uint8_t *)&t77, (void *)(gm_s1jboc8lkvac0));
                GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(5));
                gm_trqfvmjtt4sij t78 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t77, &t78);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb2:;
        {
            uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)t27) + 0));
            uint8_t t80 = (uint8_t)(t79 == ((uint8_t)1ULL));
            if (!t80) {
                goto gm_lb12;
            }
            {
                memmove(((uint8_t *)&F.l9), (((uint8_t *)t27) + 8), 64);
            }
            {
                void * t81 = (void *)((uint8_t *)&F.l1);
                void * t82 = GM_LD(void *, ((uint8_t *)&F.l9));
                gm_tvul7d1mdc2eq t83;
                gm_f_dump_expr_l3bbdps((void *)&t83, (void *)NULL, cx, NULL, t82);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t84 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t81, &t83);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_trqfvmjtt4sij t85;
                gm_f_list_ccsq5cl((void *)&t85, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l10 = t85;
            }
            gm_b16_8 t86 = GM_LD(gm_b16_8, (((uint8_t *)&F.l9) + 8));
            gm_l11 = t86;
            gm_l12 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t87 = gm_l12;
                    uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint8_t t89 = (t87 < t88);
                    if (!t89) {
                        goto gm_lb13;
                    }
                    {
                        void * t90 = GM_LD(void *, ((uint8_t *)&gm_l11));
                        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                        uint64_t t92 = gm_l12;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l13), (((uint8_t *)t90) + (uintptr_t)t92 * 80), 80);
                                }
                                {
                                    void * t93 = (void *)((uint8_t *)&F.l10);
                                    void * t94 = (void *)((uint8_t *)&F.l13);
                                    gm_tvul7d1mdc2eq t95;
                                    gm_f_dump_struct_member_q034tdn((void *)&t95, (void *)NULL, cx, NULL, t94);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t96 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t93, &t95);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 619, 13);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t97 = gm_l12;
                    uint64_t r98; bool o99 = __builtin_add_overflow(t97, ((uint64_t)1ULL), &r98);
                    uint64_t t100 = r98;
                    gm_l12 = t100;
                }
            }
gm_lb13:;
            {
                void * t101 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t102;
                GM_ST(void *, (uint8_t *)&t102, (void *)(gm_sofbtko7t8taa));
                GM_ST(uintptr_t, (uint8_t *)&t102 + 8, (uintptr_t)(4));
                gm_tvul7d1mdc2eq t103;
                gm_f_bnode_hu9fd4q((void *)&t103, (void *)NULL, cx, NULL, t102, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l10)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t104 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t101, &t103);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t105 = (uint8_t)(((((uint8_t *)&F.l9) + 24))[16] != 0);
                    if (!t105) {
                        goto gm_lb19;
                    }
                    gm_b16_8 t106 = GM_LD(gm_b16_8, (((uint8_t *)&F.l9) + 24));
                    gm_l14 = t106;
                    {
                        gm_trqfvmjtt4sij t107;
                        gm_f_list_ccsq5cl((void *)&t107, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l15 = t107;
                    }
                    gm_b16_8 t108 = gm_l14;
                    gm_l16 = t108;
                    gm_l17 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t109 = gm_l17;
                            uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint8_t t111 = (t109 < t110);
                            if (!t111) {
                                goto gm_lb20;
                            }
                            {
                                void * t112 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                uint64_t t114 = gm_l17;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l18), (((uint8_t *)t112) + (uintptr_t)t114 * 80), 80);
                                        }
                                        {
                                            void * t115 = (void *)((uint8_t *)&F.l15);
                                            void * t116 = (void *)((uint8_t *)&F.l18);
                                            gm_tvul7d1mdc2eq t117;
                                            gm_f_dump_struct_member_q034tdn((void *)&t117, (void *)NULL, cx, NULL, t116);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t118 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t115, &t117);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb23;
                                    }
gm_lb24:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 623, 17);
                                }
gm_lb23:;
                            }
gm_lb22:;
                            uint64_t t119 = gm_l17;
                            uint64_t r120; bool o121 = __builtin_add_overflow(t119, ((uint64_t)1ULL), &r120);
                            uint64_t t122 = r120;
                            gm_l17 = t122;
                        }
                    }
gm_lb20:;
                    {
                        void * t123 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t124;
                        GM_ST(void *, (uint8_t *)&t124, (void *)(gm_s9es2tos1bhfp));
                        GM_ST(uintptr_t, (uint8_t *)&t124 + 8, (uintptr_t)(4));
                        gm_tvul7d1mdc2eq t125;
                        gm_f_bnode_hu9fd4q((void *)&t125, (void *)NULL, cx, NULL, t124, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l15)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t126 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t123, &t125);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb18;
                }
gm_lb19:;
            }
gm_lb18:;
            {
                gm_b16_8 t127;
                GM_ST(void *, (uint8_t *)&t127, (void *)(gm_s11b339fv56g1));
                GM_ST(uintptr_t, (uint8_t *)&t127 + 8, (uintptr_t)(12));
                gm_trqfvmjtt4sij t128 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t127, &t128);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb12:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 604, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l19), 32);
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
inline __attribute__((aligned(4))) void gm_f_dump_tuple_elem_bul8rgi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_tuple_elem_bul8rgi F;
    void * gm_l0; /* t */
    gm_t08olq97rscn3 gm_l1; /* n */
    GM_STACK_CHECK(&F, 234u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            {
                void * t4 = gm_l0;
                uint8_t t5 = (uint8_t)((((uint8_t *)t4))[32] != 0);
                if (!t5) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&gm_l1), ((uint8_t *)t4), 32);
            }
            {
                gm_b16_8 t6;
                GM_ST(void *, (uint8_t *)&t6, (void *)(gm_s19ndlkgdtviu));
                GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(5));
                gm_tvul7d1mdc2eq t7;
                gm_f_ident_sx_kd0v352((void *)&t7, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l1)));
                void * t8 = gm_l0;
                void * t9 = (void *)(((uint8_t *)t8) + 40);
                gm_tvul7d1mdc2eq t10;
                gm_f_dump_expr_l3bbdps((void *)&t10, (void *)NULL, cx, NULL, t9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node2_b4qpqat((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t6, &t7, &t10);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t11 = gm_l0;
    uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)t11) + 136));
    if (t12) {
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_s80ddhqa1o9i9));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(6));
        void * t14 = gm_l0;
        void * t15 = (void *)(((uint8_t *)t14) + 40);
        gm_tvul7d1mdc2eq t16;
        gm_f_dump_expr_l3bbdps((void *)&t16, (void *)NULL, cx, NULL, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t13, &t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    void * t17 = gm_l0;
    void * t18 = (void *)(((uint8_t *)t17) + 40);
    gm_f_dump_expr_l3bbdps((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t18);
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
inline __attribute__((aligned(4))) void gm_f_dump_union_lit_leu6qp2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_union_lit_leu6qp2 F;
    void * gm_l0; /* u */
    void * gm_l2; /* t */
    gm_b16_8 gm_l3; /* p */
    gm_tvul7d1mdc2eq gm_l4; /* w */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    GM_STACK_CHECK(&F, 612u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4eh5qkgoio6s gm_l8;
    {
        gm_trqfvmjtt4sij t13;
        gm_f_list_ccsq5cl((void *)&t13, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t13;
    }
    {
        {
            void * t14 = gm_l0;
            uint8_t t15 = (uint8_t)(GM_LD(void *, ((uint8_t *)t14)) != 0);
            if (!t15) {
                goto gm_lb2;
            }
            void * t16 = GM_LD(void *, ((uint8_t *)t14));
            gm_l2 = t16;
            {
                void * t17 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t18;
                GM_ST(void *, (uint8_t *)&t18, (void *)(gm_s420tm9ua7ggg));
                GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(3));
                void * t19 = gm_l2;
                gm_tvul7d1mdc2eq t20;
                gm_f_dump_expr_l3bbdps((void *)&t20, (void *)NULL, cx, NULL, t19);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t21;
                gm_f_node1_gpsjtpc((void *)&t21, (void *)NULL, cx, NULL, t18, &t20);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t22 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t17, &t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t23 = gm_l0;
            uint8_t t24 = (uint8_t)(((((uint8_t *)t23) + 8))[16] != 0);
            if (!t24) {
                goto gm_lb4;
            }
            gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)t23) + 8));
            gm_l3 = t25;
            void * t26 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t27 = gm_l3;
            gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
            gm_tvul7d1mdc2eq t29;
            gm_f_dump_params_vfgaabj((void *)&t29, (void *)NULL, cx, NULL, t28);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t30 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t26, &t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        {
            {
                void * t31 = gm_l0;
                gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 32));
                gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
                gm_f_dump_constraints_68aa75n((void *)&gm_l8, (void *)NULL, cx, NULL, t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l8))[32] != 0);
            if (!t34) {
                goto gm_lb6;
            }
            {
                memmove(((uint8_t *)&gm_l4), ((uint8_t *)&gm_l8), 32);
            }
            {
                void * t35 = (void *)((uint8_t *)&F.l1);
                gm_b0_1 t36 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t35, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l4)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb5;
        }
gm_lb6:;
    }
gm_lb5:;
    void * t37 = gm_l0;
    gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)t37) + 48));
    gm_l5 = t38;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t39 = gm_l6;
            uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t41 = (t39 < t40);
            if (!t41) {
                goto gm_lb7;
            }
            {
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t44 = gm_l6;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l7), (((uint8_t *)t42) + (uintptr_t)t44 * 72), 72);
                        }
                        {
                            void * t45 = (void *)((uint8_t *)&F.l1);
                            void * t46 = (void *)((uint8_t *)&F.l7);
                            gm_tvul7d1mdc2eq t47;
                            gm_f_dump_union_member_4lopa45((void *)&t47, (void *)NULL, cx, NULL, t46);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t48 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t45, &t47);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb10;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 636, 5);
                }
gm_lb10:;
            }
gm_lb9:;
            uint64_t t49 = gm_l6;
            uint64_t r50; bool o51 = __builtin_add_overflow(t49, ((uint64_t)1ULL), &r50);
            uint64_t t52 = r50;
            gm_l6 = t52;
        }
    }
gm_lb7:;
    {
        gm_b16_8 t53;
        GM_ST(void *, (uint8_t *)&t53, (void *)(gm_s8p1h96ji9kh0));
        GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(5));
        gm_trqfvmjtt4sij t54 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t53, &t54);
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
__attribute__((aligned(4))) void gm_f_dump_union_member_4lopa45(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_union_member_4lopa45 F;
    void * gm_l0; /* m */
    void * gm_l3; /* p */
    void * gm_l4; /* x */
    gm_t63o49kghhc9t gm_l5; /* sp */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_b16_8 gm_l11; /* members */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    GM_STACK_CHECK(&F, 1115u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l16;
    {
        gm_trqfvmjtt4sij t22;
        gm_f_list_ccsq5cl((void *)&t22, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t22;
    }
    void * t23 = gm_l0;
    {
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)t23) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)0ULL));
            if (!t25) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), (((uint8_t *)t23) + 8), 64);
            }
            {
                void * t26 = (void *)((uint8_t *)&F.l1);
                gm_tvul7d1mdc2eq t27;
                gm_f_ident_sx_kd0v352((void *)&t27, &(*(gm_t08olq97rscn3 *)((uint8_t *)&F.l2)));
                gm_b0_1 t28 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t26, &t27);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t29 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l2) + 32)) != 0);
                    if (!t29) {
                        goto gm_lb4;
                    }
                    void * t30 = GM_LD(void *, (((uint8_t *)&F.l2) + 32));
                    gm_l3 = t30;
                    {
                        void * t31 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t32;
                        GM_ST(void *, (uint8_t *)&t32, (void *)(gm_sd9regb2pbgv1));
                        GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(7));
                        void * t33 = gm_l3;
                        gm_tvul7d1mdc2eq t34;
                        gm_f_dump_expr_l3bbdps((void *)&t34, (void *)NULL, cx, NULL, t33);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tvul7d1mdc2eq t35;
                        gm_f_node1_gpsjtpc((void *)&t35, (void *)NULL, cx, NULL, t32, &t34);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t36 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t31, &t35);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            {
                {
                    uint8_t t37 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l2) + 40)) != 0);
                    if (!t37) {
                        goto gm_lb6;
                    }
                    void * t38 = GM_LD(void *, (((uint8_t *)&F.l2) + 40));
                    gm_l4 = t38;
                    {
                        void * t39 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t40;
                        GM_ST(void *, (uint8_t *)&t40, (void *)(gm_s5qkai093c1q0));
                        GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(5));
                        void * t41 = gm_l4;
                        gm_tvul7d1mdc2eq t42;
                        gm_f_dump_expr_l3bbdps((void *)&t42, (void *)NULL, cx, NULL, t41);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tvul7d1mdc2eq t43;
                        gm_f_node1_gpsjtpc((void *)&t43, (void *)NULL, cx, NULL, t40, &t42);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t44 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t39, &t43);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb5;
                }
gm_lb6:;
            }
gm_lb5:;
            {
                gm_b16_8 t45;
                GM_ST(void *, (uint8_t *)&t45, (void *)(gm_spj9t9b8lqlpp));
                GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(7));
                gm_trqfvmjtt4sij t46 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t45, &t46);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb2:;
        {
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)t23) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)2ULL));
            if (!t48) {
                goto gm_lb7;
            }
            {
                memmove(((uint8_t *)&gm_l5), (((uint8_t *)t23) + 8), 24);
            }
            {
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(gm_s80ddhqa1o9i9));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(6));
                void * t50 = GM_LD(void *, ((uint8_t *)&gm_l5));
                gm_tvul7d1mdc2eq t51;
                gm_f_dump_expr_l3bbdps((void *)&t51, (void *)NULL, cx, NULL, t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t49, &t51);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb7:;
        {
            uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)t23) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)1ULL));
            if (!t53) {
                goto gm_lb8;
            }
            {
                memmove(((uint8_t *)&F.l6), (((uint8_t *)t23) + 8), 64);
            }
            {
                void * t54 = (void *)((uint8_t *)&F.l1);
                void * t55 = GM_LD(void *, ((uint8_t *)&F.l6));
                gm_tvul7d1mdc2eq t56;
                gm_f_dump_expr_l3bbdps((void *)&t56, (void *)NULL, cx, NULL, t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t57 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t54, &t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_trqfvmjtt4sij t58;
                gm_f_list_ccsq5cl((void *)&t58, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l7 = t58;
            }
            gm_b16_8 t59 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 8));
            gm_l8 = t59;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t60 = gm_l9;
                    uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t62 = (t60 < t61);
                    if (!t62) {
                        goto gm_lb9;
                    }
                    {
                        void * t63 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t65 = gm_l9;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l10), (((uint8_t *)t63) + (uintptr_t)t65 * 72), 72);
                                }
                                {
                                    void * t66 = (void *)((uint8_t *)&F.l7);
                                    void * t67 = (void *)((uint8_t *)&F.l10);
                                    gm_tvul7d1mdc2eq t68;
                                    gm_f_dump_union_member_4lopa45((void *)&t68, (void *)NULL, cx, NULL, t67);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t69 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t66, &t68);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb12;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 653, 13);
                        }
gm_lb12:;
                    }
gm_lb11:;
                    uint64_t t70 = gm_l9;
                    uint64_t r71; bool o72 = __builtin_add_overflow(t70, ((uint64_t)1ULL), &r71);
                    uint64_t t73 = r71;
                    gm_l9 = t73;
                }
            }
gm_lb9:;
            {
                void * t74 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t75;
                GM_ST(void *, (uint8_t *)&t75, (void *)(gm_sofbtko7t8taa));
                GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(4));
                gm_tvul7d1mdc2eq t76;
                gm_f_bnode_hu9fd4q((void *)&t76, (void *)NULL, cx, NULL, t75, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l7)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t77 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t74, &t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t78 = (uint8_t)(((((uint8_t *)&F.l6) + 24))[16] != 0);
                    if (!t78) {
                        goto gm_lb15;
                    }
                    gm_b16_8 t79 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 24));
                    gm_l11 = t79;
                    {
                        gm_trqfvmjtt4sij t80;
                        gm_f_list_ccsq5cl((void *)&t80, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l12 = t80;
                    }
                    gm_b16_8 t81 = gm_l11;
                    gm_l13 = t81;
                    gm_l14 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t82 = gm_l14;
                            uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                            uint8_t t84 = (t82 < t83);
                            if (!t84) {
                                goto gm_lb16;
                            }
                            {
                                void * t85 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint64_t t87 = gm_l14;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l15), (((uint8_t *)t85) + (uintptr_t)t87 * 72), 72);
                                        }
                                        {
                                            void * t88 = (void *)((uint8_t *)&F.l12);
                                            void * t89 = (void *)((uint8_t *)&F.l15);
                                            gm_tvul7d1mdc2eq t90;
                                            gm_f_dump_union_member_4lopa45((void *)&t90, (void *)NULL, cx, NULL, t89);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t91 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t88, &t90);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb19;
                                    }
gm_lb20:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 657, 17);
                                }
gm_lb19:;
                            }
gm_lb18:;
                            uint64_t t92 = gm_l14;
                            uint64_t r93; bool o94 = __builtin_add_overflow(t92, ((uint64_t)1ULL), &r93);
                            uint64_t t95 = r93;
                            gm_l14 = t95;
                        }
                    }
gm_lb16:;
                    {
                        void * t96 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t97;
                        GM_ST(void *, (uint8_t *)&t97, (void *)(gm_s9es2tos1bhfp));
                        GM_ST(uintptr_t, (uint8_t *)&t97 + 8, (uintptr_t)(4));
                        gm_tvul7d1mdc2eq t98;
                        gm_f_bnode_hu9fd4q((void *)&t98, (void *)NULL, cx, NULL, t97, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l12)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t99 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t96, &t98);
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
                gm_b16_8 t100;
                GM_ST(void *, (uint8_t *)&t100, (void *)(gm_s11b339fv56g1));
                GM_ST(uintptr_t, (uint8_t *)&t100 + 8, (uintptr_t)(12));
                gm_trqfvmjtt4sij t101 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t100, &t101);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 642, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l16), 32);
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
inline __attribute__((aligned(4))) void gm_f_dump_when_items_16tgm3i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_when_items_16tgm3i F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l2; /* e */
    GM_STACK_CHECK(&F, 385u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t4;
        gm_f_list_ccsq5cl((void *)&t4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t4;
    }
    {
        void * t5 = (void *)((uint8_t *)&F.l1);
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, ((uint8_t *)t6));
        gm_tvul7d1mdc2eq t8;
        gm_f_dump_expr_l3bbdps((void *)&t8, (void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t9 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t5, &t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t10 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sofbtko7t8taa));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(4));
        void * t12 = gm_l0;
        gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t12) + 8));
        gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&t13));
        gm_tvul7d1mdc2eq t15;
        gm_f_dump_items_atcioo9((void *)&t15, (void *)NULL, cx, NULL, t11, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t16 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t10, &t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            void * t17 = gm_l0;
            uint8_t t18 = (uint8_t)(((((uint8_t *)t17) + 24))[16] != 0);
            if (!t18) {
                goto gm_lb2;
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)t17) + 24));
            gm_l2 = t19;
            void * t20 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t21;
            GM_ST(void *, (uint8_t *)&t21, (void *)(gm_s9es2tos1bhfp));
            GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(4));
            gm_b16_8 t22 = gm_l2;
            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
            gm_tvul7d1mdc2eq t24;
            gm_f_dump_items_atcioo9((void *)&t24, (void *)NULL, cx, NULL, t21, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t25 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t20, &t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sgmcjv273u32m));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(10));
        gm_trqfvmjtt4sij t27 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t26, &t27);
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
inline __attribute__((aligned(4))) void gm_f_dump_when_stmt_hdq14ev(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_when_stmt_hdq14ev F;
    void * gm_l0; /* w */
    void * gm_l3; /* inner */
    GM_STACK_CHECK(&F, 439u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t6;
        gm_f_list_ccsq5cl((void *)&t6, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t6;
    }
    {
        void * t7 = (void *)((uint8_t *)&F.l1);
        void * t8 = gm_l0;
        void * t9 = GM_LD(void *, ((uint8_t *)t8));
        gm_tvul7d1mdc2eq t10;
        gm_f_dump_expr_l3bbdps((void *)&t10, (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t11 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t7, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t12 = (void *)((uint8_t *)&F.l1);
        void * t13 = gm_l0;
        void * t14 = (void *)(((uint8_t *)t13) + 8);
        gm_tvul7d1mdc2eq t15;
        gm_f_dump_block_5utjqg0((void *)&t15, (void *)NULL, cx, NULL, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t16 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t12, &t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t17 = gm_l0;
    {
        {
            uint8_t t18 = (uint8_t)(((((uint8_t *)t17) + 48))[48] != 0);
            if (t18) {
                goto gm_lb2;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t19 = (uint8_t)(((((uint8_t *)t17) + 48))[48] != 0);
            if (!t19) {
                goto gm_lb3;
            }
            uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)t17) + 48) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)0ULL));
            if (!t21) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&F.l2), ((((uint8_t *)t17) + 48) + 8), 40);
            }
            {
                void * t22 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t23;
                GM_ST(void *, (uint8_t *)&t23, (void *)(gm_s9es2tos1bhfp));
                GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(4));
                void * t24 = (void *)((uint8_t *)&F.l2);
                gm_tvul7d1mdc2eq t25;
                gm_f_dump_block_5utjqg0((void *)&t25, (void *)NULL, cx, NULL, t24);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t26;
                gm_f_node1_gpsjtpc((void *)&t26, (void *)NULL, cx, NULL, t23, &t25);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t27 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t22, &t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t28 = (uint8_t)(((((uint8_t *)t17) + 48))[48] != 0);
            if (!t28) {
                goto gm_lb4;
            }
            uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)t17) + 48) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)1ULL));
            if (!t30) {
                goto gm_lb4;
            }
            void * t31 = GM_LD(void *, ((((uint8_t *)t17) + 48) + 8));
            gm_l3 = t31;
            {
                void * t32 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t33;
                GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s9es2tos1bhfp));
                GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(4));
                void * t34 = gm_l3;
                gm_tvul7d1mdc2eq t35;
                gm_f_dump_when_stmt_hdq14ev((void *)&t35, (void *)NULL, cx, NULL, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t36;
                gm_f_node1_gpsjtpc((void *)&t36, (void *)NULL, cx, NULL, t33, &t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t37 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t32, &t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 323, 5);
    }
gm_lb1:;
    {
        gm_b16_8 t38;
        GM_ST(void *, (uint8_t *)&t38, (void *)(gm_s4dis7c905evg));
        GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(9));
        gm_trqfvmjtt4sij t39 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t38, &t39);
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
__attribute__((aligned(4))) uint8_t gm_f_fits_mco2o3v(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fits_mco2o3v F;
    void * gm_l0; /* sx */
    void * gm_l1; /* budget */
    gm_b16_8 gm_l2; /* s */
    gm_b16_8 gm_l3; /* items */
    uint8_t gm_l4; /* brk */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_tvul7d1mdc2eq gm_l7; /* item */
    GM_STACK_CHECK(&F, 425u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    void * t12 = gm_l0;
    {
        {
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)t12) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)0ULL));
            if (!t14) {
                goto gm_lb2;
            }
            gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)t12) + 8));
            gm_l2 = t15;
            void * t16 = gm_l1;
            void * t17 = gm_l1;
            int64_t t18 = GM_LD(int64_t, ((uint8_t *)t17));
            gm_b16_8 t19 = gm_l2;
            uint64_t t20 = gm_f_char_count_76unqru(t19);
            if (!((uint64_t)(t20) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srck6bk8q21r07v, 66, 24);
            int64_t t21 = (int64_t)t20;
            int64_t r22; bool o23 = __builtin_sub_overflow(t18, t21, &r22);
            if (o23) gm_trap("integer overflow in `-`", gm_srck6bk8q21r07v, 66, 13);
            int64_t t24 = r22;
            GM_ST(int64_t, ((uint8_t *)t16), t24);
            void * t25 = gm_l1;
            int64_t t26 = GM_LD(int64_t, ((uint8_t *)t25));
            uint8_t t27 = (t26 >= ((int64_t)0LL));
            F.ret = t27;
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t12) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)1ULL));
            if (!t29) {
                goto gm_lb3;
            }
            gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)t12) + 8));
            gm_l3 = t30;
            uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 16));
            gm_l4 = t31;
            {
                {
                    uint8_t t32 = gm_l4;
                    if (!t32) {
                        goto gm_lb5;
                    }
                    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint8_t t34 = (t33 > ((uint64_t)1ULL));
                    if (!t34) {
                        goto gm_lb5;
                    }
                    F.ret = ((uint8_t)0);
                    goto gm_fret;
                }
gm_lb5:;
            }
gm_lb4:;
            void * t35 = gm_l1;
            void * t36 = gm_l1;
            int64_t t37 = GM_LD(int64_t, ((uint8_t *)t36));
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint64_t t39 = (t38 > ((uint64_t)1ULL) ? t38 : ((uint64_t)1ULL));
            if (!((uint64_t)(t39) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srck6bk8q21r07v, 71, 28);
            int64_t t40 = (int64_t)t39;
            int64_t r41; bool o42 = __builtin_add_overflow(((int64_t)2LL), t40, &r41);
            if (o42) gm_trap("integer overflow in `+`", gm_srck6bk8q21r07v, 71, 24);
            int64_t t43 = r41;
            int64_t r44; bool o45 = __builtin_sub_overflow(t43, ((int64_t)1LL), &r44);
            if (o45) gm_trap("integer overflow in `-`", gm_srck6bk8q21r07v, 71, 24);
            int64_t t46 = r44;
            int64_t r47; bool o48 = __builtin_sub_overflow(t37, t46, &r47);
            if (o48) gm_trap("integer overflow in `-`", gm_srck6bk8q21r07v, 71, 13);
            int64_t t49 = r47;
            GM_ST(int64_t, ((uint8_t *)t35), t49);
            void * t50 = gm_l1;
            int64_t t51 = GM_LD(int64_t, ((uint8_t *)t50));
            uint8_t t52 = (t51 < ((int64_t)0LL));
            if (t52) {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            gm_b16_8 t53 = gm_l3;
            gm_l5 = t53;
            gm_l6 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t54 = gm_l6;
                    uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t56 = (t54 < t55);
                    if (!t56) {
                        goto gm_lb6;
                    }
                    {
                        void * t57 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t59 = gm_l6;
                        {
                            {
                                memmove(((uint8_t *)&gm_l7), (((uint8_t *)t57) + (uintptr_t)t59 * 32), 32);
                                void * t60 = (void *)((uint8_t *)&gm_l7);
                                void * t61 = gm_l1;
                                uint8_t t62 = gm_f_fits_mco2o3v(t60, t61);
                                uint8_t t63 = (uint8_t)!t62;
                                if (t63) {
                                    F.ret = ((uint8_t)0);
                                    goto gm_fret;
                                }
                                goto gm_lb9;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 73, 13);
                        }
gm_lb9:;
                    }
gm_lb8:;
                    uint64_t t64 = gm_l6;
                    uint64_t r65; bool o66 = __builtin_add_overflow(t64, ((uint64_t)1ULL), &r65);
                    uint64_t t67 = r65;
                    gm_l6 = t67;
                }
            }
gm_lb6:;
            F.ret = ((uint8_t)1);
            goto gm_fret;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 64, 5);
    }
gm_lb1:;
    uint8_t t68 = gm_l8;
    F.ret = t68;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_flat_hstd39j(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_flat_hstd39j F;
    void * gm_l0; /* sx */
    void * gm_l1; /* out */
    gm_b16_8 gm_l2; /* s */
    gm_b16_8 gm_l3; /* items */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    gm_tvul7d1mdc2eq gm_l7; /* item */
    GM_STACK_CHECK(&F, 406u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_toho9hmgj287v gm_l8;
    void * t10 = gm_l0;
    {
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t10) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)0ULL));
            if (!t12) {
                goto gm_lb2;
            }
            gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 8));
            gm_l2 = t13;
            void * t14 = gm_l1;
            gm_b16_8 t15 = gm_l2;
            gm_b0_1 t16 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t14, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t10) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)1ULL));
            if (!t18) {
                goto gm_lb3;
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 8));
            gm_l3 = t19;
            void * t20 = gm_l1;
            gm_b0_1 t21 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t20, ((uint8_t)40ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t22 = gm_l3;
            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
            gm_l4 = t23;
            gm_l5 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t24 = gm_l5;
                    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t26 = (t24 < t25);
                    if (!t26) {
                        goto gm_lb4;
                    }
                    {
                        {
                            uint64_t t27 = gm_l5;
                            void * t28 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t30 = gm_l5;
                            gm_tvul7d1mdc2eq t31 = GM_LD(gm_tvul7d1mdc2eq, (((uint8_t *)t28) + (uintptr_t)t30 * 32));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l8 + 0), t27);
                            GM_ST(gm_tvul7d1mdc2eq, ((uint8_t *)&gm_l8 + 8), t31);
                        }
                        {
                            {
                                uint64_t t32 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
                                gm_l6 = t32;
                                memmove(((uint8_t *)&gm_l7), (((uint8_t *)&gm_l8) + 8), 32);
                                uint64_t t33 = gm_l6;
                                uint8_t t34 = (t33 > ((uint64_t)0ULL));
                                if (t34) {
                                    void * t35 = gm_l1;
                                    gm_b0_1 t36 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t35, ((uint8_t)32ULL));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                void * t37 = (void *)((uint8_t *)&gm_l7);
                                void * t38 = gm_l1;
                                gm_b0_1 t39 = gm_f_flat_hstd39j((void *)NULL, cx, NULL, t37, t38);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb7;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 86, 13);
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint64_t t40 = gm_l5;
                    uint64_t r41; bool o42 = __builtin_add_overflow(t40, ((uint64_t)1ULL), &r41);
                    uint64_t t43 = r41;
                    gm_l5 = t43;
                }
            }
gm_lb4:;
            void * t44 = gm_l1;
            gm_b0_1 t45 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t44, ((uint8_t)41ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 82, 5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_float_suffix_7g3bh9c(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_float_suffix_7g3bh9c F;
    gm_t9qkh0rsooc8d gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 119u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8;
            GM_ST(void *, (uint8_t *)&t8, (void *)(gm_shnig5tqtdedi));
            GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(3));
            gm_l1 = t8;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)1ULL));
            if (!t10) {
                goto gm_lb3;
            }
            gm_b16_8 t11;
            GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sm9e81djuncnu));
            GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(3));
            gm_l1 = t11;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)2ULL));
            if (!t13) {
                goto gm_lb4;
            }
            gm_b16_8 t14;
            GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sqqajgod2bb4o));
            GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(3));
            gm_l1 = t14;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 151, 56);
    }
gm_lb1:;
    gm_b16_8 t15 = gm_l1;
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void gm_f_ident_sx_kd0v352(void *gm_out, const void * a0);
__attribute__((aligned(4))) gm_tvul7d1mdc2eq gm_f_ident_sx_kd0v352_c(gm_t08olq97rscn3 a0) { gm_tvul7d1mdc2eq gm_r; gm_f_ident_sx_kd0v352(&gm_r, &a0); return gm_r; }
inline __attribute__((aligned(4))) void gm_f_make_list_cicccjr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, uint8_t a2) {
    struct gm_fr_make_list_cicccjr F;
    gm_b16_8 gm_l0; /* head */
    uint8_t gm_l2; /* brk */
    GM_STACK_CHECK(&F, 194u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_ccsq5cl((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t4 = gm_l0;
        gm_tvul7d1mdc2eq t5;
        GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t5 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t5 + 8), t4);
        gm_b0_1 t6 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t3, &t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t7 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)a1));
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
    gm_b0_1 t10 = gm_f_extend_i72a9oi((void *)NULL, cx, NULL, t7, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        uint8_t t12 = gm_l2;
        gm_th2lqbo77pvsc t13;
        GM_ST(uint8_t, (uint8_t *)&t13 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t13 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t13 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t11);
        GM_ST(uint8_t, ((uint8_t *)&t13 + 16), t12);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 0), ((uint8_t)1ULL));
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 8), t13);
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
extern __attribute__((aligned(4))) void gm_f_node1_gpsjtpc(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_node2_b4qpqat(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, const void * a2) {
    struct gm_fr_node2_b4qpqat F;
    gm_b16_8 gm_l0; /* head */
    gm_tvul7d1mdc2eq gm_l1; /* x */
    gm_tvul7d1mdc2eq gm_l2; /* y */
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    memcpy(&gm_l2, a2, sizeof gm_l2);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_ccsq5cl((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l3);
        gm_b0_1 t4 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t3, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t5 = (void *)((uint8_t *)&F.l3);
        gm_b0_1 t6 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t5, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t7 = gm_l0;
        gm_trqfvmjtt4sij t8 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t7, &t8);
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
extern __attribute__((aligned(4))) void gm_f_node_dm1r8dn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_attrs_a5l439c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_attrs_a5l439c F;
    void * gm_l0; /* v */
    gm_b16_8 gm_l1; /* attrs */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 169u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t7 = gm_l1;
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
                void * t11 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t13 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t11) + (uintptr_t)t13 * 72), 72);
                        }
                        {
                            void * t14 = gm_l0;
                            void * t15 = (void *)((uint8_t *)&F.l4);
                            gm_tvul7d1mdc2eq t16;
                            gm_f_dump_attr_qdd7k06((void *)&t16, (void *)NULL, cx, NULL, t15);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t17 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t14, &t16);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 190, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t18 = gm_l3;
            uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
            uint64_t t21 = r19;
            gm_l3 = t21;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_render_7k3fqtk(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, void * a2) {
    struct gm_fr_render_7k3fqtk F;
    void * gm_l0; /* sx */
    int64_t gm_l1; /* indent */
    void * gm_l2; /* out */
    int64_t gm_l3; /* budget */
    gm_b16_8 gm_l4; /* items */
    uint8_t gm_l5; /* brk */
    int64_t gm_l6; /* col */
    uint8_t gm_l7; /* inline */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    gm_tvul7d1mdc2eq gm_l11; /* item */
    int64_t gm_l12; /* room */
    int64_t gm_l14; /* <tmp> */
    int64_t gm_l15; /* <tmp> */
    GM_STACK_CHECK(&F, 784u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_toho9hmgj287v gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    int64_t t17 = gm_l1;
    int64_t r18; bool o19 = __builtin_sub_overflow(((int64_t)92LL), t17, &r18);
    if (o19) gm_trap("integer overflow in `-`", gm_srck6bk8q21r07v, 96, 15);
    int64_t t20 = r18;
    gm_l3 = t20;
    void * t21 = gm_l0;
    void * t22 = (void *)((uint8_t *)&gm_l3);
    uint8_t t23 = gm_f_fits_mco2o3v(t21, t22);
    if (t23) {
        void * t24 = gm_l0;
        void * t25 = gm_l2;
        gm_b0_1 t26 = gm_f_flat_hstd39j((void *)NULL, cx, NULL, t24, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            void * t27 = gm_l0;
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t27) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)1ULL));
            if (!t29) {
                goto gm_lb2;
            }
            gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)t27) + 8));
            gm_l4 = t30;
            uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t27) + 8) + 16));
            gm_l5 = t31;
            void * t32 = gm_l2;
            gm_b0_1 t33 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t32, ((uint8_t)40ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            int64_t t34 = gm_l1;
            int64_t r35; bool o36 = __builtin_add_overflow(t34, ((int64_t)1LL), &r35);
            if (o36) gm_trap("integer overflow in `+`", gm_srck6bk8q21r07v, 105, 12);
            int64_t t37 = r35;
            gm_l6 = t37;
            gm_l7 = ((uint8_t)1);
            gm_b16_8 t38 = gm_l4;
            gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
            gm_l8 = t39;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t40 = gm_l9;
                    uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t42 = (t40 < t41);
                    if (!t42) {
                        goto gm_lb3;
                    }
                    {
                        {
                            uint64_t t43 = gm_l9;
                            void * t44 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t46 = gm_l9;
                            gm_tvul7d1mdc2eq t47 = GM_LD(gm_tvul7d1mdc2eq, (((uint8_t *)t44) + (uintptr_t)t46 * 32));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l16 + 0), t43);
                            GM_ST(gm_tvul7d1mdc2eq, ((uint8_t *)&gm_l16 + 8), t47);
                        }
                        {
                            {
                                uint64_t t48 = GM_LD(uint64_t, ((uint8_t *)&gm_l16));
                                gm_l10 = t48;
                                memmove(((uint8_t *)&gm_l11), (((uint8_t *)&gm_l16) + 8), 32);
                                uint8_t t49 = gm_l7;
                                if (t49) {
                                    int64_t t50 = gm_l6;
                                    int64_t r51; bool o52 = __builtin_sub_overflow(((int64_t)92LL), t50, &r51);
                                    if (o52) gm_trap("integer overflow in `-`", gm_srck6bk8q21r07v, 109, 21);
                                    int64_t t53 = r51;
                                    int64_t r54; bool o55 = __builtin_sub_overflow(t53, ((int64_t)1LL), &r54);
                                    if (o55) gm_trap("integer overflow in `-`", gm_srck6bk8q21r07v, 109, 21);
                                    int64_t t56 = r54;
                                    gm_l12 = t56;
                                    {
                                        {
                                            uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                                            uint8_t t58 = (uint8_t)(t57 == ((uint8_t)0ULL));
                                            if (!t58) {
                                                goto gm_lb9;
                                            }
                                            gm_l18 = ((uint8_t)1);
                                            goto gm_lb8;
                                        }
gm_lb9:;
                                        {
                                            gm_l18 = ((uint8_t)0);
                                            goto gm_lb8;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 110, 16);
                                    }
gm_lb8:;
                                    uint8_t t59 = gm_l18;
                                    if (t59) {
                                        gm_l17 = ((uint8_t)1);
                                    } else {
                                        uint8_t t60 = gm_l5;
                                        uint8_t t61 = (uint8_t)!t60;
                                        if (t61) {
                                            uint64_t t62 = gm_l10;
                                            uint8_t t63 = (t62 > ((uint64_t)0ULL));
                                            gm_l20 = t63;
                                        } else {
                                            gm_l20 = ((uint8_t)0);
                                        }
                                        uint8_t t64 = gm_l20;
                                        if (t64) {
                                            void * t65 = (void *)((uint8_t *)&gm_l11);
                                            void * t66 = (void *)((uint8_t *)&gm_l12);
                                            uint8_t t67 = gm_f_fits_mco2o3v(t65, t66);
                                            gm_l19 = t67;
                                        } else {
                                            gm_l19 = ((uint8_t)0);
                                        }
                                        uint8_t t68 = gm_l19;
                                        gm_l17 = t68;
                                    }
                                    uint8_t t69 = gm_l17;
                                    if (t69) {
                                        gm_trqfvmjtt4sij t70;
                                        gm_f_list_uvfu1k1((void *)&t70, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l13 = t70;
                                        void * t71 = (void *)((uint8_t *)&gm_l11);
                                        void * t72 = (void *)((uint8_t *)&F.l13);
                                        gm_b0_1 t73 = gm_f_flat_hstd39j((void *)NULL, cx, NULL, t71, t72);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint64_t t74 = gm_l10;
                                        uint8_t t75 = (t74 > ((uint64_t)0ULL));
                                        if (t75) {
                                            void * t76 = gm_l2;
                                            gm_b0_1 t77 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t76, ((uint8_t)32ULL));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            int64_t t78 = gm_l6;
                                            int64_t r79; bool o80 = __builtin_add_overflow(t78, ((int64_t)1LL), &r79);
                                            if (o80) gm_trap("integer overflow in `+`", gm_srck6bk8q21r07v, 115, 21);
                                            int64_t t81 = r79;
                                            gm_l6 = t81;
                                        }
                                        int64_t t82 = gm_l6;
                                        gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                                        gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&t83));
                                        uint64_t t85 = gm_f_char_count_76unqru(t84);
                                        if (!((uint64_t)(t85) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srck6bk8q21r07v, 117, 24);
                                        int64_t t86 = (int64_t)t85;
                                        int64_t r87; bool o88 = __builtin_add_overflow(t82, t86, &r87);
                                        if (o88) gm_trap("integer overflow in `+`", gm_srck6bk8q21r07v, 117, 17);
                                        int64_t t89 = r87;
                                        gm_l6 = t89;
                                        void * t90 = gm_l2;
                                        gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                                        gm_b16_8 t92 = GM_LD(gm_b16_8, ((uint8_t *)&t91));
                                        gm_b0_1 t93 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t90, t92);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb5;
                                    }
                                    gm_l7 = ((uint8_t)0);
                                }
                                void * t94 = gm_l2;
                                gm_b0_1 t95 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t94, ((uint8_t)10ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l15 = ((int64_t)0LL);
                                int64_t t96 = gm_l1;
                                int64_t r97; bool o98 = __builtin_add_overflow(t96, ((int64_t)2LL), &r97);
                                if (o98) gm_trap("integer overflow in `+`", gm_srck6bk8q21r07v, 124, 21);
                                int64_t t99 = r97;
                                gm_l14 = t99;
                                {
                                    for (;;) {
                                        int64_t t100 = gm_l15;
                                        int64_t t101 = gm_l14;
                                        uint8_t t102 = (t100 < t101);
                                        if (!t102) {
                                            goto gm_lb11;
                                        }
                                        {
                                            {
                                                {
                                                    void * t103 = gm_l2;
                                                    gm_b0_1 t104 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t103, ((uint8_t)32ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb14;
                                                }
gm_lb15:;
                                                gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 124, 9);
                                            }
gm_lb14:;
                                        }
gm_lb13:;
                                        int64_t t105 = gm_l15;
                                        int64_t r106; bool o107 = __builtin_add_overflow(t105, ((int64_t)1LL), &r106);
                                        int64_t t108 = r106;
                                        gm_l15 = t108;
                                    }
                                }
gm_lb11:;
                                void * t109 = (void *)((uint8_t *)&gm_l11);
                                int64_t t110 = gm_l1;
                                int64_t r111; bool o112 = __builtin_add_overflow(t110, ((int64_t)2LL), &r111);
                                if (o112) gm_trap("integer overflow in `+`", gm_srck6bk8q21r07v, 125, 23);
                                int64_t t113 = r111;
                                void * t114 = gm_l2;
                                gm_b0_1 t115 = gm_f_render_7k3fqtk((void *)NULL, cx, NULL, t109, t113, t114);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 107, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t116 = gm_l9;
                    uint64_t r117; bool o118 = __builtin_add_overflow(t116, ((uint64_t)1ULL), &r117);
                    uint64_t t119 = r117;
                    gm_l9 = t119;
                }
            }
gm_lb3:;
            void * t120 = gm_l2;
            gm_b0_1 t121 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t120, ((uint8_t)41ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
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
inline __attribute__((aligned(4))) void gm_f_str_lit_a2k13t3(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_str_lit_a2k13t3 F;
    gm_tibupt4dmcqai gm_l0; /* s */
    gm_b16_8 gm_l1; /* head */
    GM_STACK_CHECK(&F, 174u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&gm_l0, a0, sizeof gm_l0);
    {
        {
            uint8_t t6 = GM_LD(uint8_t, ((((uint8_t *)&gm_l0) + 16) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8;
            GM_ST(void *, (uint8_t *)&t8, (void *)(gm_s6pilvbjelm5p));
            GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(3));
            gm_l1 = t8;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t9 = GM_LD(uint8_t, ((((uint8_t *)&gm_l0) + 16) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)1ULL));
            if (!t10) {
                goto gm_lb3;
            }
            gm_b16_8 t11;
            GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sltau19rt9o73));
            GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(7));
            gm_l1 = t11;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)&gm_l0) + 16) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)2ULL));
            if (!t13) {
                goto gm_lb4;
            }
            gm_b16_8 t14;
            GM_ST(void *, (uint8_t *)&t14, (void *)(gm_squ5nrnqo0b0l));
            GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(5));
            gm_l1 = t14;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 143, 13);
    }
gm_lb1:;
    {
        gm_b16_8 t15 = gm_l1;
        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l0));
        gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
        gm_tvul7d1mdc2eq t18;
        gm_f_atom_of_bytes_dj32elq((void *)&t18, (void *)NULL, cx, NULL, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t15, &t18);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unop_name_j99tcv9(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_unop_name_j99tcv9 F;
    gm_t9qkh0rsooc8d gm_l0; /* op */
    GM_STACK_CHECK_SHALLOW(&F, 173u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)0ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_b16_8 t11;
            GM_ST(void *, (uint8_t *)&t11, (void *)(gm_seb76g152eseg));
            GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(3));
            gm_l1 = t11;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)1ULL));
            if (!t13) {
                goto gm_lb3;
            }
            gm_b16_8 t14;
            GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sgs4qi36v3o5v));
            GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(7));
            gm_l1 = t14;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)2ULL));
            if (!t16) {
                goto gm_lb4;
            }
            gm_b16_8 t17;
            GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sukutl224cgkm));
            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(7));
            gm_l1 = t17;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)3ULL));
            if (!t19) {
                goto gm_lb5;
            }
            gm_b16_8 t20;
            GM_ST(void *, (uint8_t *)&t20, (void *)(gm_sn581p3lbgrjg));
            GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(8));
            gm_l1 = t20;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)4ULL));
            if (!t22) {
                goto gm_lb6;
            }
            gm_b16_8 t23;
            GM_ST(void *, (uint8_t *)&t23, (void *)(gm_s4fd35uidvgkn));
            GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(3));
            gm_l1 = t23;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)5ULL));
            if (!t25) {
                goto gm_lb7;
            }
            gm_b16_8 t26;
            GM_ST(void *, (uint8_t *)&t26, (void *)(gm_scvhpklutvpjg));
            GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(3));
            gm_l1 = t26;
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 164, 40);
    }
gm_lb1:;
    gm_b16_8 t27 = gm_l1;
    F.ret = t27;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_visibility_u2ipb12(void *gm_out, gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_visibility_u2ipb12 F;
    gm_t9qkh0rsooc8d gm_l0; /* vis */
    GM_STACK_CHECK_SHALLOW(&F, 63u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l1;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            memset(&gm_l1, 0, sizeof gm_l1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)1ULL));
            if (!t9) {
                goto gm_lb3;
            }
            gm_b16_8 t10;
            GM_ST(void *, (uint8_t *)&t10, (void *)(gm_shofa8pdml9fb));
            GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(12));
            GM_ST(uint8_t, (uint8_t *)&gm_l1 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l1 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l1 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l1), t10);
            ((uint8_t *)&gm_l1)[16] = 1;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)2ULL));
            if (!t12) {
                goto gm_lb4;
            }
            gm_b16_8 t13;
            GM_ST(void *, (uint8_t *)&t13, (void *)(gm_sjqs7q3ostqbm));
            GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(3));
            GM_ST(uint8_t, (uint8_t *)&gm_l1 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l1 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l1 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l1), t13);
            ((uint8_t *)&gm_l1)[16] = 1;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 196, 49);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l1), 24);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_th2lqbo77pvsc gm_f_visibility_u2ipb12_c(gm_t9qkh0rsooc8d a0) { gm_th2lqbo77pvsc gm_r; gm_f_visibility_u2ipb12(&gm_r, a0); return gm_r; }
