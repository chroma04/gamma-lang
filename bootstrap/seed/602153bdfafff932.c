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
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_t88rcucg1b7uk a[3]; } gm_t10fqegjtup5b;
typedef struct { gm_t88rcucg1b7uk f0; gm_tl874t2atnlh3 f1; } gm_t2i8ne5ibd7v4;
typedef struct { gm_tl874t2atnlh3 f0; gm_tl874t2atnlh3 f1; } gm_t2p74ki8sl4an;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
_Static_assert(sizeof(gm_t66j1im9ip128) == 32 && _Alignof(gm_t66j1im9ip128) == 8 && offsetof(gm_t66j1im9ip128, f0) == 0 && offsetof(gm_t66j1im9ip128, f1) == 8 && offsetof(gm_t66j1im9ip128, f2) == 16 && offsetof(gm_t66j1im9ip128, f3) == 24, "layout of `ScopeMark`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; } f1; } gm_t8588ma2cr9d7;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { gm_tmn7n0n9raou5 f0; void * f1; } gm_t8jsc4n9vp2ib;
typedef struct { gm_t88rcucg1b7uk f0; gm_tl874t2atnlh3 f1; gm_b16_8 f2; uint8_t f3; uint8_t f4; uint8_t pe[6]; } gm_t91vm1g0k2rpm;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta612fil812pm) == 24 && _Alignof(gm_ta612fil812pm) == 8 && offsetof(gm_ta612fil812pm, f0) == 0 && offsetof(gm_ta612fil812pm, f1) == 8 && offsetof(gm_ta612fil812pm, f2) == 16, "layout of `(is_and: bool, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tbbqefuhv2r8h) == 24 && _Alignof(gm_tbbqefuhv2r8h) == 8 && offsetof(gm_tbbqefuhv2r8h, f0) == 0 && offsetof(gm_tbbqefuhv2r8h, f1) == 8 && offsetof(gm_tbbqefuhv2r8h, f2) == 16, "layout of `Arm`");
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_t66j1im9ip128 f0; uint8_t f1; uint8_t pe[7]; } gm_td8hfgklo8dil;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tgabaikr08mjg;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; } gm_thsh8t5u55gps;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tf5srh4mp4b3i f1; uint8_t f2; uint8_t pe[7]; } gm_tjpqvfd72o62u;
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
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_ts78ca2amthgu;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t10fqegjtup5b) == 12 && _Alignof(gm_t10fqegjtup5b) == 4 && offsetof(gm_t10fqegjtup5b, a) == 0, "layout of `[3]Ty`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; gm_tkn42u7na3t81 v1; } f1; } gm_t1qr0p6kln6tf;
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
_Static_assert(sizeof(gm_t2i8ne5ibd7v4) == 16 && _Alignof(gm_t2i8ne5ibd7v4) == 4 && offsetof(gm_t2i8ne5ibd7v4, f0) == 0 && offsetof(gm_t2i8ne5ibd7v4, f1) == 4, "layout of `(ty: Ty, span: Span)`");
_Static_assert(sizeof(gm_t2p74ki8sl4an) == 24 && _Alignof(gm_t2p74ki8sl4an) == 4 && offsetof(gm_t2p74ki8sl4an, f0) == 0 && offsetof(gm_t2p74ki8sl4an, f1) == 12, "layout of `(Span, Span)`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t8588ma2cr9d7) == 12 && _Alignof(gm_t8588ma2cr9d7) == 4 && offsetof(gm_t8588ma2cr9d7, f0) == 0 && offsetof(gm_t8588ma2cr9d7, f1) == 4, "layout of `Builtin`");
typedef struct { gm_tjpqvfd72o62u f0; uint8_t f1; uint8_t pe[7]; } gm_t8cc1mtbrhlpt;
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { gm_t2i8ne5ibd7v4 f0; uint8_t f1; uint8_t pe[3]; } gm_t8uadrbfpr7kk;
_Static_assert(sizeof(gm_t91vm1g0k2rpm) == 40 && _Alignof(gm_t91vm1g0k2rpm) == 8 && offsetof(gm_t91vm1g0k2rpm, f0) == 0 && offsetof(gm_t91vm1g0k2rpm, f1) == 4 && offsetof(gm_t91vm1g0k2rpm, f2) == 16 && offsetof(gm_t91vm1g0k2rpm, f3) == 32 && offsetof(gm_t91vm1g0k2rpm, f4) == 33, "layout of `NumericObligation`");
typedef struct { gm_ts6oqppjh0ba3 f0; gm_ts6oqppjh0ba3 f1; } gm_t9ldr1q5hn9fq;
typedef struct { gm_t8588ma2cr9d7 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_t9q8lhljes74c;
typedef struct { void * f0; gm_th2lqbo77pvsc f1; } gm_tagc77imt2chm;
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
_Static_assert(sizeof(gm_td8hfgklo8dil) == 40 && _Alignof(gm_td8hfgklo8dil) == 8 && offsetof(gm_td8hfgklo8dil, f0) == 0 && offsetof(gm_td8hfgklo8dil, f1) == 32, "layout of `?ScopeMark`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
_Static_assert(sizeof(gm_tgabaikr08mjg) == 40 && _Alignof(gm_tgabaikr08mjg) == 8 && offsetof(gm_tgabaikr08mjg, f0) == 0 && offsetof(gm_tgabaikr08mjg, f1) == 16 && offsetof(gm_tgabaikr08mjg, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { gm_tbngattl1fo51 f0; uint8_t f1; uint8_t pe[3]; } gm_thetuhtouve7f;
_Static_assert(sizeof(gm_thsh8t5u55gps) == 20 && _Alignof(gm_thsh8t5u55gps) == 4 && offsetof(gm_thsh8t5u55gps, f0) == 0 && offsetof(gm_thsh8t5u55gps, f1) == 4 && offsetof(gm_thsh8t5u55gps, f2) == 8, "layout of `(from: Ty, to: Ty, span: Span)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tjpqvfd72o62u) == 32 && _Alignof(gm_tjpqvfd72o62u) == 8 && offsetof(gm_tjpqvfd72o62u, f0) == 0 && offsetof(gm_tjpqvfd72o62u, f1) == 8 && offsetof(gm_tjpqvfd72o62u, f2) == 24, "layout of `SoaInfo`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tlr9dp305htm7) == 24 && _Alignof(gm_tlr9dp305htm7) == 8 && offsetof(gm_tlr9dp305htm7, f0) == 0 && offsetof(gm_tlr9dp305htm7, f1) == 8, "layout of `CondPart`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t2i8ne5ibd7v4 v0; gm_thsh8t5u55gps v1; gm_t2i8ne5ibd7v4 v2; gm_t91vm1g0k2rpm v3; } f1; } gm_tpm220j5qhjke;
typedef struct { gm_trqfvmjtt4sij f0; uint8_t f1; uint8_t pe[7]; } gm_tqetrgo0q24b5;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttggq7ng4kp3p v0; gm_tpe1hv3fekn05 v1; gm_t3mf58gv9kf3n v2; gm_tpe1hv3fekn05 v3; void * v4; gm_tgtub0v94d5u5 v5; } f1; } gm_trcmmd12cefb1;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_ts78ca2amthgu) == 40 && _Alignof(gm_ts78ca2amthgu) == 8 && offsetof(gm_ts78ca2amthgu, f0) == 0 && offsetof(gm_ts78ca2amthgu, f1) == 8 && offsetof(gm_ts78ca2amthgu, f2) == 24, "layout of `(ty: Ty, name: string, span: Span)`");
_Static_assert(sizeof(gm_t1qr0p6kln6tf) == 12 && _Alignof(gm_t1qr0p6kln6tf) == 4 && offsetof(gm_t1qr0p6kln6tf, f0) == 0 && offsetof(gm_t1qr0p6kln6tf, f1) == 4, "layout of `LabelValue`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; uint32_t v17; gm_tnpifv20irnph v18; uint32_t v19; } f1; } gm_t53at80pfdus3;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; void * v1; gm_tlcl4u558l6p5 v2; void * v3; void * v4; void * v5; gm_tagc77imt2chm v6; gm_b16_8 v7; } f1; } gm_t672h5ilhuiqu;
_Static_assert(sizeof(gm_t8cc1mtbrhlpt) == 40 && _Alignof(gm_t8cc1mtbrhlpt) == 8 && offsetof(gm_t8cc1mtbrhlpt, f0) == 0 && offsetof(gm_t8cc1mtbrhlpt, f1) == 32, "layout of `?SoaInfo`");
typedef struct { gm_th2lqbo77pvsc f0; uint32_t f1; uint8_t f2; uint8_t p3[3]; gm_t1qr0p6kln6tf f3; uint8_t pe[4]; } gm_t8enl5g7b22jb;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t8uadrbfpr7kk) == 20 && _Alignof(gm_t8uadrbfpr7kk) == 4 && offsetof(gm_t8uadrbfpr7kk, f0) == 0 && offsetof(gm_t8uadrbfpr7kk, f1) == 16, "layout of `?(ty: Ty, at: Span)`");
_Static_assert(sizeof(gm_t9ldr1q5hn9fq) == 4 && _Alignof(gm_t9ldr1q5hn9fq) == 1 && offsetof(gm_t9ldr1q5hn9fq, f0) == 0 && offsetof(gm_t9ldr1q5hn9fq, f1) == 2, "layout of `(BinOp, BinOp)`");
_Static_assert(sizeof(gm_t9q8lhljes74c) == 32 && _Alignof(gm_t9q8lhljes74c) == 8 && offsetof(gm_t9q8lhljes74c, f0) == 0 && offsetof(gm_t9q8lhljes74c, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_tagc77imt2chm) == 32 && _Alignof(gm_tagc77imt2chm) == 8 && offsetof(gm_tagc77imt2chm, f0) == 0 && offsetof(gm_tagc77imt2chm, f1) == 8, "layout of `PathPattern`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_thetuhtouve7f) == 12 && _Alignof(gm_thetuhtouve7f) == 4 && offsetof(gm_thetuhtouve7f, f0) == 0 && offsetof(gm_thetuhtouve7f, f1) == 8, "layout of `?(inclusive: bool, elem: Ty)`");
typedef struct { gm_tbci5ospk5nnn f0; gm_tbci5ospk5nnn f1; } gm_tngtuiuskn938;
_Static_assert(sizeof(gm_tpm220j5qhjke) == 48 && _Alignof(gm_tpm220j5qhjke) == 8 && offsetof(gm_tpm220j5qhjke, f0) == 0 && offsetof(gm_tpm220j5qhjke, f1) == 8, "layout of `Obligation`");
_Static_assert(sizeof(gm_tqetrgo0q24b5) == 48 && _Alignof(gm_tqetrgo0q24b5) == 8 && offsetof(gm_tqetrgo0q24b5, f0) == 0 && offsetof(gm_tqetrgo0q24b5, f1) == 40, "layout of `?List(usize)`");
_Static_assert(sizeof(gm_trcmmd12cefb1) == 32 && _Alignof(gm_trcmmd12cefb1) == 8 && offsetof(gm_trcmmd12cefb1, f0) == 0 && offsetof(gm_trcmmd12cefb1, f1) == 8, "layout of `Stmt`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_t53at80pfdus3) == 56 && _Alignof(gm_t53at80pfdus3) == 8 && offsetof(gm_t53at80pfdus3, f0) == 0 && offsetof(gm_t53at80pfdus3, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_t672h5ilhuiqu) == 40 && _Alignof(gm_t672h5ilhuiqu) == 8 && offsetof(gm_t672h5ilhuiqu, f0) == 0 && offsetof(gm_t672h5ilhuiqu, f1) == 8, "layout of `PatternKind`");
_Static_assert(sizeof(gm_t8enl5g7b22jb) == 48 && _Alignof(gm_t8enl5g7b22jb) == 8 && offsetof(gm_t8enl5g7b22jb, f0) == 0 && offsetof(gm_t8enl5g7b22jb, f1) == 24 && offsetof(gm_t8enl5g7b22jb, f2) == 28 && offsetof(gm_t8enl5g7b22jb, f3) == 32, "layout of `LabelInfo`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_t672h5ilhuiqu f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tchftectkig9o;
typedef struct { gm_t8enl5g7b22jb f0; uint8_t f1; uint8_t pe[7]; } gm_te5gbhu3us3k4;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; gm_tngtuiuskn938 v1; uint8_t v2; } f1; } gm_tkhefsnf04npe;
_Static_assert(sizeof(gm_tngtuiuskn938) == 96 && _Alignof(gm_tngtuiuskn938) == 8 && offsetof(gm_tngtuiuskn938, f0) == 0 && offsetof(gm_tngtuiuskn938, f1) == 48, "layout of `Rat`");
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tkhefsnf04npe v1; uint32_t v2; gm_ts78ca2amthgu v3; gm_t88rcucg1b7uk v4; } f1; } gm_ta6d02vm4prht;
typedef struct { gm_t1s75i08qtptd f0; gm_tchftectkig9o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tadebv0hfcfqk;
_Static_assert(sizeof(gm_tchftectkig9o) == 64 && _Alignof(gm_tchftectkig9o) == 8 && offsetof(gm_tchftectkig9o, f0) == 0 && offsetof(gm_tchftectkig9o, f1) == 8 && offsetof(gm_tchftectkig9o, f2) == 48, "layout of `Pattern`");
_Static_assert(sizeof(gm_te5gbhu3us3k4) == 56 && _Alignof(gm_te5gbhu3us3k4) == 8 && offsetof(gm_te5gbhu3us3k4, f0) == 0 && offsetof(gm_te5gbhu3us3k4, f1) == 48, "layout of `?LabelInfo`");
_Static_assert(sizeof(gm_tkhefsnf04npe) == 104 && _Alignof(gm_tkhefsnf04npe) == 8 && offsetof(gm_tkhefsnf04npe, f0) == 0 && offsetof(gm_tkhefsnf04npe, f1) == 8, "layout of `Untyped`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tkn42u7na3t81 v8; gm_t88rcucg1b7uk v9; gm_t3rcjibl8kkg4 v10; gm_t08olq97rscn3 v11; uint32_t v12; gm_tcc1rq4n1avb2 v13; gm_t3877pk7lv748 v14; void * v15; gm_tbl8il92l97ut v16; gm_tlcl4u558l6p5 v17; gm_tao63pk3r18v5 v18; void * v19; void * v20; void * v21; void * v22; uint32_t v23; uint32_t v24; uint32_t v25; gm_t8ghgl2jj0qha v26; gm_trl9d7m1k5lbd v27; gm_ta612fil812pm v28; gm_t8jsc4n9vp2ib v29; gm_t9q8lhljes74c v30; gm_to76jli3bqddq v31; gm_b16_8 v32; gm_b16_8 v33; void * v34; gm_ttggq7ng4kp3p v35; void * v36; gm_tsplfr33dsvji v37; gm_t3dcoc7077t1q v38; gm_t083kd7b1kkag v39; gm_tlcl4u558l6p5 v40; gm_tkaapcii86udk v41; gm_tlcl4u558l6p5 v42; void * v43; gm_trl2khmuphncd v44; gm_t710lsrq1m8gk v45; gm_teo9d4mncjfdu v46; gm_te9hrk0u35rev v47; gm_ttggq7ng4kp3p v48; void * v49; gm_t3mf58gv9kf3n v50; void * v51; void * v52; void * v53; void * v54; gm_tandvbt63uk7n v55; gm_t710lsrq1m8gk v56; } f1; } gm_tmun1frmr8p8u;
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
typedef struct { gm_tchftectkig9o f0; uint8_t f1; uint8_t pe[7]; } gm_tvsta7bc9agmp;
_Static_assert(sizeof(gm_ta6d02vm4prht) == 112 && _Alignof(gm_ta6d02vm4prht) == 8 && offsetof(gm_ta6d02vm4prht, f0) == 0 && offsetof(gm_ta6d02vm4prht, f1) == 8, "layout of `LocalBinding`");
_Static_assert(sizeof(gm_tadebv0hfcfqk) == 120 && _Alignof(gm_tadebv0hfcfqk) == 8 && offsetof(gm_tadebv0hfcfqk, f0) == 0 && offsetof(gm_tadebv0hfcfqk, f1) == 40 && offsetof(gm_tadebv0hfcfqk, f2) == 104, "layout of `PatArg`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tmun1frmr8p8u f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_th7vjdre624ls;
_Static_assert(sizeof(gm_tmun1frmr8p8u) == 64 && _Alignof(gm_tmun1frmr8p8u) == 8 && offsetof(gm_tmun1frmr8p8u, f0) == 0 && offsetof(gm_tmun1frmr8p8u, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_tvsta7bc9agmp) == 72 && _Alignof(gm_tvsta7bc9agmp) == 8 && offsetof(gm_tvsta7bc9agmp, f0) == 0 && offsetof(gm_tvsta7bc9agmp, f1) == 64, "layout of `?Pattern`");
_Static_assert(sizeof(gm_th7vjdre624ls) == 88 && _Alignof(gm_th7vjdre624ls) == 8 && offsetof(gm_th7vjdre624ls, f0) == 0 && offsetof(gm_th7vjdre624ls, f1) == 8 && offsetof(gm_th7vjdre624ls, f2) == 72, "layout of `Expr`");
struct gm_fr_block_of_2gjl2i1 {
    gm_frame h;
    void * ret;
};
struct gm_fr_block_q09sn1p {
    gm_frame h;
    void * ret;
};
struct gm_fr_block_typed_e7svg7n {
    gm_frame h;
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
struct gm_fr_counting_loop_s4u2ugd {
    gm_frame h;
    gm_trqfvmjtt4sij l9; /* cond */
    gm_trqfvmjtt4sij l10; /* more */
    void * ret;
};
struct gm_fr_deinit_pal9hnf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_q21h982 {
    gm_frame h;
    gm_b0_1 ret;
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
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fv6i5s8 {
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
struct gm_fr_empty_slice_ilis91k {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lmbdkhb_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_qm5tp1g {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_r9g5q6n {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_v3vjiet {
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
struct gm_fr_extend_nkql463_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_each_value_5qklbg7 {
    gm_frame h;
    gm_tl874t2atnlh3 l4; /* span */
    gm_trqfvmjtt4sij l19; /* stmts */
    gm_trqfvmjtt4sij l35; /* items */
    gm_trqfvmjtt4sij l42; /* stmts */
    gm_trqfvmjtt4sij l48; /* stmts */
    gm_trqfvmjtt4sij l57; /* stmts */
    void * ret;
};
struct gm_fr_for_loop_b6hjsbq {
    gm_frame h;
    void * ret;
};
struct gm_fr_format_2bpp75h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ftgbk9j {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_h1n6lc9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_t00o2ec {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vc9g56o {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_has_infer_3o82a0b {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_in_expr_su8ofmp {
    gm_frame h;
    gm_trqfvmjtt4sij l20; /* vals */
    gm_trqfvmjtt4sij l29; /* members */
    gm_trqfvmjtt4sij l30; /* etys */
    gm_trqfvmjtt4sij l42; /* lets */
    gm_trqfvmjtt4sij l59; /* items */
    gm_trqfvmjtt4sij l60; /* jts */
    gm_trqfvmjtt4sij l66; /* stmts */
    void * ret;
};
struct gm_fr_increment_12n73t5 {
    gm_frame h;
    gm_trcmmd12cefb1 ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_join_members_97aedtg {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* all */
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_t53at80pfdus3 ret;
};
struct gm_fr_list_58nr42v_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_6l26q4a {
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
struct gm_fr_list_nof7vfj {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_s1kpkpr {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_ttksl9g {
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
struct gm_fr_list_vp1djv1_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_local_uqanlaq {
    gm_frame h;
    void * ret;
};
struct gm_fr_local_v2g2tii {
    gm_frame h;
    void * ret;
};
struct gm_fr_loop_with_pattern_d8vl0mj {
    gm_frame h;
    gm_tchftectkig9o l8; /* pat_ast */
    gm_trqfvmjtt4sij l9; /* args */
    gm_tchftectkig9o l12; /* p */
    gm_trqfvmjtt4sij l14; /* binds */
    gm_trqfvmjtt4sij l20; /* arms */
    gm_trqfvmjtt4sij l22; /* stmts */
    void * ret;
};
struct gm_fr_mk_9bc97fd {
    gm_frame h;
    gm_tmun1frmr8p8u l1; /* kind */
    void * ret;
};
struct gm_fr_note_qualified_member_440fm4s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_one_08qg1op {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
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
struct gm_fr_push_7koe9lk {
    gm_frame h;
    gm_tpm220j5qhjke l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_bpovr2k_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_d6c76ud_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_d943vgp_2 {
    gm_frame h;
    gm_th7vjdre624ls l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_eb7kbhp_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_k3l9nic {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_l74t9rq {
    gm_frame h;
    gm_tadebv0hfcfqk l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_pf02nv6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_qmsa0in {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_range_loop_44fv3au {
    gm_frame h;
    gm_tl874t2atnlh3 l6; /* span */
    gm_trqfvmjtt4sij l11; /* stmts */
    gm_trqfvmjtt4sij l14; /* stop */
    gm_trqfvmjtt4sij l15; /* more */
    gm_trqfvmjtt4sij l16; /* parts */
    gm_trqfvmjtt4sij l18; /* cond */
    void * ret;
};
struct gm_fr_range_test_tqcppmu {
    gm_frame h;
    gm_t88rcucg1b7uk l5; /* ty */
    gm_tl874t2atnlh3 l8; /* span */
    uint32_t l10; /* tmp */
    gm_trqfvmjtt4sij l14; /* stmts */
    void * ret;
};
struct gm_fr_regrow_4bta8ne_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_5719f1b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_61fb705_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ehmu1l9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_emnjbt3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h08har5_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h9tbucc_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j4iu2lk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_t5pgl2t {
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
struct gm_fr_slice_5dt9121 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_temp_ilbvj8q {
    gm_frame h;
    uint32_t ret;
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
struct gm_fr_tuple_elem_join_om8llaj {
    gm_frame h;
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_tuple_l3i6trt {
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
struct gm_fr_x_3s1slev {
    gm_frame h;
    void * ret;
};
struct gm_fr_zero_s25l990 {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9opt703bs7(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbqb4gb1d92(const uint8_t *a, const uint8_t *b);
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_array_th8sdi3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_block_expected_bv4ukm2(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_tkn42u7na3t81 a3);
inline __attribute__((aligned(4))) void * gm_f_block_of_2gjl2i1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_block_q09sn1p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2);
inline __attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_counting_loop_s4u2ugd(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint32_t a3, gm_t88rcucg1b7uk a4, void * a5, void * a6);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_3l5mhoj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_binds_rk1ncsj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_deinit_pal9hnf(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_q21h982(void * a0);
__attribute__((aligned(4))) void gm_f_early_fallback_error_4lq49mb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3v2gjd4_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fv6i5s8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ilis91k(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lmbdkhb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qm5tp1g(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r9g5q6n(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_v3vjiet(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void);
__attribute__((aligned(4))) uint8_t gm_f_eq_allowed_d841u9b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_nkql463_2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_for_each_value_5qklbg7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_for_iterator_cc5qo7n(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_for_loop_b6hjsbq(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_forget_label_breaks_vl4mn72(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2bpp75h(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ftgbk9j(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h1n6lc9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t00o2ec(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vc9g56o(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_has_infer_3o82a0b(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_has_spread_bndtpd6(gm_b16_8 a0);
__attribute__((aligned(4))) void * gm_f_in_expr_su8ofmp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_in_patterns_mi6p7hb(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_increment_12n73t5(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_irrefutable_lpkmeii(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_is_pattern_operand_p51tban(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint8_t gm_f_is_positional_array_6sufsk8(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_join_members_97aedtg(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_join_type_cck70vp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_58nr42v_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_6l26q4a(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s1kpkpr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ttksl9g(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void * gm_f_local_uqanlaq(void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void * gm_f_local_v2g2tii(void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_loop_with_pattern_d8vl0mj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, void * a3, gm_b16_8 a4, void * a5);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_module_of_n0d5f6n(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_new_dsbahke(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_new_label_3207tcb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2, gm_t1qr0p6kln6tf a3);
__attribute__((aligned(4))) uint32_t gm_f_new_local_003h9es(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_note_embedded_read_65rhfav(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_note_qualified_member_440fm4s(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint8_t gm_f_packed_place_5ck3439(void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_pattern_5gn6kid(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, void * a4);
__attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_place_mutability_0tlm4g8(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_t9805qtonbsag gm_f_pop_570g79n(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_dt2bd2s(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_ruvva9t(void *gm_out, void * a0);
inline __attribute__((aligned(4))) void gm_f_pop_scope_g5j7o4e(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_suovrtr(void *gm_out, void * a0);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7koe9lk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bpovr2k_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_eb7kbhp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l74t9rq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pf02nv6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_qmsa0in(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_scope_mu7j3lg(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_range_loop_44fv3au(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, gm_t88rcucg1b7uk a4, uint8_t a5);
__attribute__((aligned(4))) gm_thetuhtouve7f gm_f_range_of_dmmo768(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_range_test_tqcppmu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, void * a3, void * a4, gm_t88rcucg1b7uk a5, uint8_t a6, uint8_t a7, gm_tl874t2atnlh3 a8);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4bta8ne_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5719f1b(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ehmu1l9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_emnjbt3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h9tbucc_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t5pgl2t(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_restore_scope_edqq1v8(void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_set_fallback_s66n99d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_soa_deref_uiefo9t(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_soa_for_ovoqsoj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, const void * a3);
__attribute__((aligned(4))) void gm_f_soa_of_jufdcj2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_steps_for_768gb3b(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_to_c2nvemb(gm_cseahvg8v7p0vs a0, gm_cseahvg8v7p0vs a1);
inline __attribute__((aligned(4))) void gm_f_truncate_7r782uc(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_daelje0(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_dsb08pk(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_upeumbt(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_tuple_elem_join_om8llaj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_tuple_l3i6trt(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_type_member_94v4i31(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_type_of_name_oqtujpn(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unify_operands_5sp7j1j(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_unify_t2qjv2p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_using_slice_792h6nm(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void * gm_f_x_3s1slev(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern uint8_t gm_k1ci04hg3pd[40] __attribute__((aligned(8)));
extern uint8_t gm_kn1k0rc59ml[40] __attribute__((aligned(8)));
extern uint8_t gm_kqo3mlkd8q1[40] __attribute__((aligned(8)));
extern const uint8_t gm_s5958kaiuh54g[84];
extern const uint8_t gm_sa4nk3mrdf2d0[36];
extern const uint8_t gm_sg50kn7lo9hgn[86];
extern const uint8_t gm_sg8s3e7n1hsck[34];
extern const uint8_t gm_shv1k5m05egbe[6];
extern const uint8_t gm_skue5huof65fj[80];
extern const uint8_t gm_sl4ns6hobicht[6];
extern const uint8_t gm_smdscldu1a8hg[42];
extern const uint8_t gm_so4bvja70211d[63];
extern const uint8_t gm_so4k586t2v79t[64];
extern const uint8_t gm_sp1srk1sv0crk[52];
extern const uint8_t gm_sp6ona76fn0di[13];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srclfnv05vuf0b8[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_ssk8mqd1u6nn7[52];
extern const uint8_t gm_su22guvkav5b5[21];
extern const gm_tmpl gm_tplaggdk85jgg2m;
extern const gm_tmpl gm_tplb2ihdc8dbskd;
extern const gm_tmpl gm_tplkun0h8smcrq9;
extern const gm_tmpl gm_tpllqboe50ngs7g;
extern const gm_tmpl gm_tplvqpq1chrhvno;
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eq9opt703bs7(const uint8_t *a, const uint8_t *b) {
    if (!gm_eqff85ac10o3(a + 0, b + 0)) return false;
    if (!gm_eqff85ac10o3(a + 12, b + 12)) return false;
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
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
    return true;
}
inline __attribute__((aligned(4))) void * gm_f_block_of_2gjl2i1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_block_of_2gjl2i1 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* stmts */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_l1;
    gm_tl874t2atnlh3 t6 = gm_l2;
    void * t7 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t4, t5, ((void *)0), t6);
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
inline __attribute__((aligned(4))) void * gm_f_block_q09sn1p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2) {
    struct gm_fr_block_q09sn1p F;
    void * gm_l0; /* cx */
    void * gm_l1; /* b */
    uint8_t gm_l2; /* value */
    GM_STACK_CHECK(&F, 66u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    uint8_t t4 = gm_l2;
    gm_tkn42u7na3t81 t5;
    memset(&t5, 0, sizeof t5);
    void * t6 = gm_f_block_expected_bv4ukm2((void *)NULL, cx, NULL, t2, t3, t4, t5);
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
inline __attribute__((aligned(4))) void gm_f_deinit_pal9hnf(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_pal9hnf F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)8ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 166, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))GM_PTR_UNTAG(t18))(t9, t12, t17, ((uint64_t)8ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_fv6i5s8();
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
inline __attribute__((aligned(4))) void gm_f_deinit_q21h982(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_q21h982 F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)4ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 166, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))GM_PTR_UNTAG(t18))(t9, t12, t17, ((uint64_t)4ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_rcd2jln();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fv6i5s8(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fv6i5s8 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ilis91k(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ilis91k F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r9g5q6n(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_r9g5q6n F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 120)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_v3vjiet(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_v3vjiet F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2bpp75h(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_2bpp75h F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_so4bvja70211d));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(62));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplkun0h8smcrq9), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ftgbk9j(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ftgbk9j F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5958kaiuh54g));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(83));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplb2ihdc8dbskd), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h1n6lc9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h1n6lc9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sp1srk1sv0crk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpllqboe50ngs7g), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t00o2ec(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_t00o2ec F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg50kn7lo9hgn));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(85));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplaggdk85jgg2m), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vc9g56o(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_vc9g56o F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssk8mqd1u6nn7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvqpq1chrhvno), t3);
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
inline __attribute__((aligned(4))) void gm_f_list_6l26q4a(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_6l26q4a F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ilis91k();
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
inline __attribute__((aligned(4))) void gm_f_list_s1kpkpr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s1kpkpr F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fv6i5s8();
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
inline __attribute__((aligned(4))) void gm_f_list_ttksl9g(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ttksl9g F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_r9g5q6n();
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
inline __attribute__((aligned(4))) void * gm_f_local_uqanlaq(void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_local_uqanlaq F;
    uint32_t gm_l0; /* id */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK(&F, 116u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t88rcucg1b7uk t2 = gm_l1;
    uint32_t t3 = gm_l0;
    gm_tl874t2atnlh3 t4 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&((struct gm_fr_for_each_value_5qklbg7 *)((&F.h)->up))->l4));
    gm_tmun1frmr8p8u t5;
    memset(&t5, 0, sizeof t5);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)14ULL));
    GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t3);
    void * t6 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t2, &t5, t4);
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
inline __attribute__((aligned(4))) void * gm_f_local_v2g2tii(void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_local_v2g2tii F;
    uint32_t gm_l0; /* id */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK(&F, 116u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t88rcucg1b7uk t2 = gm_l1;
    uint32_t t3 = gm_l0;
    gm_tl874t2atnlh3 t4 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&((struct gm_fr_range_loop_44fv3au *)((&F.h)->up))->l6));
    gm_tmun1frmr8p8u t5;
    memset(&t5, 0, sizeof t5);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)14ULL));
    GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t3);
    void * t6 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t2, &t5, t4);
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
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_one_08qg1op F;
    GM_STACK_CHECK(&F, 0u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_f_from_u64_ud13q5v((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, ((uint64_t)1ULL));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7koe9lk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7koe9lk F;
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
        gm_b16_8 t9 = gm_f_empty_slice_qm5tp1g();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_emnjbt3((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d6c76ud_2 F;
    void * gm_l0; /* l */
    gm_trcmmd12cefb1 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_vj3ckdj_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h08har5_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l74t9rq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_l74t9rq F;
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
        gm_b16_8 t9 = gm_f_empty_slice_r9g5q6n();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_t5pgl2t((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 120), ((uint8_t *)&F.l1), 120);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 120)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pf02nv6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_push_pf02nv6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_fv6i5s8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5719f1b((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_qmsa0in(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_qmsa0in F;
    void * gm_l0; /* l */
    gm_t2p74ki8sl4an gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_v3vjiet();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ehmu1l9((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5719f1b(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5719f1b F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ehmu1l9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ehmu1l9 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_emnjbt3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_emnjbt3 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t5pgl2t(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_t5pgl2t F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)120ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_temp_ilbvj8q F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shv1k5m05egbe));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tl874t2atnlh3 t5 = gm_l2;
    uint32_t t6 = gm_f_new_local_003h9es((void *)NULL, cx, NULL, t2, t3, t4, ((uint8_t)1), t5);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_tuple_l3i6trt(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_tuple_l3i6trt F;
    void * gm_l0; /* t */
    gm_b16_8 gm_l1; /* elems */
    GM_STACK_CHECK(&F, 180u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_empty_slice_5nn7ph0();
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_t6j6smj7qoctu t6;
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t3);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_t53at80pfdus3 t7;
    GM_ST(uint8_t, (uint8_t *)&t7 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t7 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t7 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t7 + 40, 0);
    GM_ST(uint64_t, (uint8_t *)&t7 + 48, 0);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)12ULL));
    GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&t7 + 8), t6);
    gm_t88rcucg1b7uk t8 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t7);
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
inline __attribute__((aligned(4))) void * gm_f_x_3s1slev(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_x_3s1slev F;
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t88rcucg1b7uk t2 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_range_test_tqcppmu *)((&F.h)->up))->l5));
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_range_test_tqcppmu *)((&F.h)->up))->l10));
    gm_tl874t2atnlh3 t4 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&((struct gm_fr_range_test_tqcppmu *)((&F.h)->up))->l8));
    gm_tmun1frmr8p8u t5;
    memset(&t5, 0, sizeof t5);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)14ULL));
    GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t3);
    void * t6 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t2, &t5, t4);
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
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_zero_s25l990 F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_go2qg0b((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t2);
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
inline __attribute__((aligned(4))) void * gm_f_counting_loop_s4u2ugd(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint32_t a3, gm_t88rcucg1b7uk a4, void * a5, void * a6) {
    struct gm_fr_counting_loop_s4u2ugd F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    uint32_t gm_l3; /* i */
    gm_t88rcucg1b7uk gm_l4; /* ity */
    void * gm_l5; /* bound */
    void * gm_l6; /* item */
    gm_tl874t2atnlh3 gm_l7; /* span */
    void * gm_l8; /* lt */
    GM_STACK_CHECK(&F, 622u);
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
    void * t2 = gm_l1;
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t2) + 104));
    gm_l7 = t3;
    {
        void * t4 = gm_l0;
        void * t5 = GM_LD(void *, (((uint8_t *)t4) + 384));
        void * t6 = (void *)(((uint8_t *)t5) + 8);
        gm_t88rcucg1b7uk t7 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t8 = gm_l4;
        uint32_t t9 = gm_l3;
        gm_tl874t2atnlh3 t10 = gm_l7;
        gm_ts6oqppjh0ba3 t11;
        GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)10ULL));
        gm_tmun1frmr8p8u t12;
        memset(&t12, 0, sizeof t12);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)14ULL));
        GM_ST(uint32_t, ((uint8_t *)&t12 + 8), t9);
        void * t13 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t8, &t12, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t14 = gm_l5;
        gm_trl9d7m1k5lbd t15;
        GM_ST(uint16_t, (uint8_t *)&t15 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t15 + 4, 0);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t15 + 0), t11);
        GM_ST(void *, ((uint8_t *)&t15 + 8), t13);
        GM_ST(void *, ((uint8_t *)&t15 + 16), t14);
        gm_tl874t2atnlh3 t16 = gm_l7;
        gm_tmun1frmr8p8u t17;
        memset(&t17, 0, sizeof t17);
        GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)29ULL));
        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t17 + 8), t15);
        void * t18 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t7, &t17, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t18;
    }
    {
        gm_trqfvmjtt4sij t19;
        gm_f_list_v5d1o9b_2((void *)&t19, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t19;
    }
    {
        void * t20 = (void *)((uint8_t *)&F.l9);
        void * t21 = gm_l8;
        gm_tlr9dp305htm7 t22;
        GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t22 + 16, 0);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)0ULL));
        GM_ST(void *, ((uint8_t *)&t22 + 8), t21);
        gm_b0_1 t23 = gm_f_push_eb7kbhp_2((void *)NULL, cx, NULL, t20, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_trqfvmjtt4sij t24;
        gm_f_list_ir0h3tc_2((void *)&t24, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t24;
    }
    {
        void * t25 = (void *)((uint8_t *)&F.l10);
        uint32_t t26 = gm_l3;
        gm_t88rcucg1b7uk t27 = gm_l4;
        gm_tl874t2atnlh3 t28 = gm_l7;
        gm_trcmmd12cefb1 t29;
        gm_f_increment_12n73t5((void *)&t29, (void *)NULL, cx, NULL, t26, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t30 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t25, &t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t31 = gm_l0;
    void * t32 = gm_l1;
    gm_t88rcucg1b7uk t33 = gm_l2;
    void * t34 = gm_l6;
    gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
    void * t36 = gm_l0;
    void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
    gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
    gm_tl874t2atnlh3 t39 = gm_l7;
    void * t40 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t37, t38, t39);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t41 = gm_f_loop_with_pattern_d8vl0mj((void *)NULL, cx, NULL, t31, t32, t33, t34, t35, t40);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t41;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_for_each_value_5qklbg7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_for_each_value_5qklbg7 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    void * gm_l2; /* src0 */
    void * gm_l3; /* tys */
    void * gm_l5; /* src */
    gm_tjpqvfd72o62u gm_l6; /* info */
    void * gm_l7; /* s */
    gm_t88rcucg1b7uk gm_l8; /* st */
    void * gm_l9; /* slice */
    gm_t88rcucg1b7uk gm_l10; /* elem */
    gm_t88rcucg1b7uk gm_l11; /* e */
    gm_t88rcucg1b7uk gm_l12; /* e */
    gm_t88rcucg1b7uk gm_l13; /* e */
    gm_tqs5p4n2tq19v gm_l14; /* m */
    uint8_t gm_l15; /* x */
    uint32_t gm_l16; /* t */
    gm_t88rcucg1b7uk gm_l17; /* sty */
    void * gm_l18; /* s */
    uint8_t gm_l20; /* c */
    gm_t88rcucg1b7uk gm_l21; /* pointee */
    gm_t88rcucg1b7uk gm_l22; /* e */
    gm_t88rcucg1b7uk gm_l23; /* e */
    void * gm_l24; /* arr */
    gm_b16_8 gm_l25; /* elems */
    gm_t88rcucg1b7uk gm_l26; /* e0 */
    gm_tkn42u7na3t81 gm_l27; /* joined */
    gm_t88rcucg1b7uk gm_l28; /* j */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint64_t gm_l31; /* k */
    gm_t88rcucg1b7uk gm_l32; /* a */
    gm_t88rcucg1b7uk gm_l33; /* b */
    uint32_t gm_l34; /* t */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint64_t gm_l38; /* k */
    void * gm_l39; /* field */
    void * gm_l40; /* arr */
    void * gm_l41; /* lp */
    gm_tbngattl1fo51 gm_l43; /* r */
    uint32_t gm_l44; /* t */
    void * gm_l45; /* lo */
    void * gm_l46; /* hi */
    void * gm_l47; /* lp */
    gm_t88rcucg1b7uk gm_l49; /* sty */
    gm_t88rcucg1b7uk gm_l50; /* usize_t */
    uint32_t gm_l51; /* s */
    uint32_t gm_l52; /* i */
    gm_closure gm_l53; /* local */
    void * gm_l54; /* len */
    void * gm_l55; /* item */
    void * gm_l56; /* lp */
    GM_STACK_CHECK(&F, 4884u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t8cc1mtbrhlpt gm_l58;
    void * gm_l59;
    gm_t53at80pfdus3 gm_l60;
    gm_t53at80pfdus3 gm_l61;
    uint8_t gm_l62;
    uint8_t gm_l63;
    gm_t9qkh0rsooc8d gm_l64;
    void * gm_l65;
    gm_thetuhtouve7f gm_l66;
    {
        void * t45 = gm_l0;
        void * t46 = GM_LD(void *, (((uint8_t *)t45) + 384));
        void * t47 = (void *)(((uint8_t *)t46) + 8);
        gm_l3 = t47;
        void * t48 = gm_l1;
        gm_tl874t2atnlh3 t49 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t48) + 104));
        F.l4 = t49;
        void * t50 = gm_l0;
        void * t51 = gm_l2;
        void * t52 = gm_f_soa_deref_uiefo9t((void *)NULL, cx, NULL, t50, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t52;
        {
            {
                {
                    void * t53 = gm_l0;
                    void * t54 = gm_l5;
                    gm_f_soa_of_jufdcj2((void *)&gm_l58, (void *)NULL, cx, NULL, t53, t54);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l58))[32] != 0);
                if (!t55) {
                    goto gm_lb2;
                }
                {
                    memmove(((uint8_t *)&gm_l6), ((uint8_t *)&gm_l58), 32);
                }
                {
                    void * t56 = gm_l0;
                    void * t57 = gm_l1;
                    void * t58 = gm_l5;
                    void * t59 = gm_f_soa_for_ovoqsoj((void *)NULL, cx, NULL, t56, t57, t58, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l6)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t59;
                    goto gm_fret;
                }
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                void * t60 = gm_l0;
                void * t61 = gm_l5;
                void * t62 = gm_f_using_slice_792h6nm((void *)NULL, cx, NULL, t60, t61);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l59 = t62;
                uint8_t t63 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l59)) != 0);
                if (!t63) {
                    goto gm_lb4;
                }
                void * t64 = GM_LD(void *, ((uint8_t *)&gm_l59));
                gm_l7 = t64;
                void * t65 = gm_l7;
                gm_l5 = t65;
                goto gm_lb3;
            }
gm_lb4:;
            void * t66 = gm_l0;
            void * t67 = gm_l5;
            gm_th2lqbo77pvsc t68;
            memset(&t68, 0, sizeof t68);
            gm_b0_1 t69 = gm_f_note_embedded_read_65rhfav((void *)NULL, cx, NULL, t66, t67, &t68);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
gm_lb3:;
        void * t70 = gm_l0;
        void * t71 = (void *)(((uint8_t *)t70) + 440);
        void * t72 = gm_l0;
        void * t73 = GM_LD(void *, (((uint8_t *)t72) + 384));
        void * t74 = gm_l5;
        gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t74));
        gm_t88rcucg1b7uk t76 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t71, t73, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t76;
        void * t77 = gm_l5;
        gm_l9 = t77;
        gm_t88rcucg1b7uk t78 = gm_l8;
        gm_l10 = t78;
        void * t79 = gm_l3;
        gm_t88rcucg1b7uk t80 = gm_l8;
        gm_f_kind_jcnt4hm((void *)&gm_l60, t79, GM_CONV(gm_csguankko4lmhd, t80));
        {
            {
                {
                    uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t82 = (uint8_t)(t81 == ((uint8_t)10ULL));
                    if (!t82) {
                        goto gm_lb6;
                    }
                    gm_t88rcucg1b7uk t83 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l60) + 8) + 4));
                    gm_l11 = t83;
                    gm_t88rcucg1b7uk t84 = gm_l11;
                    gm_l10 = t84;
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    {
                        {
                            uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                            uint8_t t86 = (uint8_t)(t85 == ((uint8_t)11ULL));
                            if (!t86) {
                                goto gm_lb9;
                            }
                            gm_t88rcucg1b7uk t87 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l60) + 8) + 8));
                            gm_l12 = t87;
                            goto gm_lb8;
                        }
gm_lb9:;
                        {
                            uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                            uint8_t t89 = (uint8_t)(t88 == ((uint8_t)20ULL));
                            if (!t89) {
                                goto gm_lb10;
                            }
                            gm_t88rcucg1b7uk t90 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l60) + 8) + 4));
                            gm_l12 = t90;
                            goto gm_lb8;
                        }
gm_lb10:;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_t88rcucg1b7uk t91 = gm_l12;
                    gm_l10 = t91;
                    void * t92 = gm_l0;
                    void * t93 = gm_l5;
                    gm_tqs5p4n2tq19v t94 = gm_f_place_mutability_0tlm4g8(t92, t93);
                    gm_l14 = t94;
                    void * t95 = gm_l0;
                    void * t96 = GM_LD(void *, (((uint8_t *)t95) + 384));
                    void * t97 = gm_l5;
                    uint8_t t98 = gm_f_packed_place_5ck3439(t96, t97);
                    if (t98) {
                        gm_tqs5p4n2tq19v t99;
                        memset(&t99, 0, sizeof t99);
                        gm_l14 = t99;
                    }
                    {
                        {
                            uint8_t t100 = (uint8_t)((((uint8_t *)&gm_l14))[1] != 0);
                            if (!t100) {
                                goto gm_lb12;
                            }
                            uint8_t t101 = GM_LD(uint8_t, ((uint8_t *)&gm_l14));
                            gm_l15 = t101;
                            {
                                void * t102 = gm_l3;
                                uint8_t t103 = gm_l15;
                                uint8_t t104 = (uint8_t)!t103;
                                gm_t88rcucg1b7uk t105 = gm_l12;
                                gm_t88rcucg1b7uk t106 = gm_f_slice_5dt9121((void *)NULL, cx, NULL, t102, t104, t105);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t107 = gm_l5;
                                gm_tao63pk3r18v5 t108;
                                GM_ST(uint8_t, (uint8_t *)&t108 + 25, 0);
                                GM_ST(uint16_t, (uint8_t *)&t108 + 26, 0);
                                GM_ST(uint32_t, (uint8_t *)&t108 + 28, 0);
                                GM_ST(void *, ((uint8_t *)&t108 + 0), t107);
                                GM_ST(void *, ((uint8_t *)&t108 + 8), ((void *)0));
                                GM_ST(void *, ((uint8_t *)&t108 + 16), ((void *)0));
                                GM_ST(uint8_t, ((uint8_t *)&t108 + 24), ((uint8_t)0));
                                gm_tl874t2atnlh3 t109 = F.l4;
                                gm_tmun1frmr8p8u t110;
                                GM_ST(uint8_t, (uint8_t *)&t110 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t110 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t110 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t110 + 40, 0);
                                GM_ST(uint64_t, (uint8_t *)&t110 + 48, 0);
                                GM_ST(uint64_t, (uint8_t *)&t110 + 56, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)20ULL));
                                GM_ST(gm_tao63pk3r18v5, ((uint8_t *)&t110 + 8), t108);
                                void * t111 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t106, &t110, t109);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l9 = t111;
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                        void * t112 = gm_l0;
                        gm_t88rcucg1b7uk t113 = gm_l8;
                        gm_tl874t2atnlh3 t114 = F.l4;
                        uint32_t t115 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t112, t113, t114);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l16 = t115;
                        void * t116 = gm_l3;
                        gm_t88rcucg1b7uk t117 = gm_l12;
                        gm_t88rcucg1b7uk t118 = gm_f_slice_5dt9121((void *)NULL, cx, NULL, t116, ((uint8_t)1), t117);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l17 = t118;
                        {
                            gm_t88rcucg1b7uk t119 = gm_l17;
                            gm_t88rcucg1b7uk t120 = gm_l8;
                            uint32_t t121 = gm_l16;
                            gm_tl874t2atnlh3 t122 = F.l4;
                            gm_tmun1frmr8p8u t123;
                            memset(&t123, 0, sizeof t123);
                            GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)14ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t123 + 8), t121);
                            void * t124 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t120, &t123, t122);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tao63pk3r18v5 t125;
                            GM_ST(uint8_t, (uint8_t *)&t125 + 25, 0);
                            GM_ST(uint16_t, (uint8_t *)&t125 + 26, 0);
                            GM_ST(uint32_t, (uint8_t *)&t125 + 28, 0);
                            GM_ST(void *, ((uint8_t *)&t125 + 0), t124);
                            GM_ST(void *, ((uint8_t *)&t125 + 8), ((void *)0));
                            GM_ST(void *, ((uint8_t *)&t125 + 16), ((void *)0));
                            GM_ST(uint8_t, ((uint8_t *)&t125 + 24), ((uint8_t)0));
                            gm_tl874t2atnlh3 t126 = F.l4;
                            gm_tmun1frmr8p8u t127;
                            GM_ST(uint8_t, (uint8_t *)&t127 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t127 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t127 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t127 + 40, 0);
                            GM_ST(uint64_t, (uint8_t *)&t127 + 48, 0);
                            GM_ST(uint64_t, (uint8_t *)&t127 + 56, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)20ULL));
                            GM_ST(gm_tao63pk3r18v5, ((uint8_t *)&t127 + 8), t125);
                            void * t128 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t119, &t127, t126);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l18 = t128;
                        }
                        {
                            gm_trqfvmjtt4sij t129;
                            gm_f_list_ir0h3tc_2((void *)&t129, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l19 = t129;
                        }
                        {
                            void * t130 = (void *)((uint8_t *)&F.l19);
                            uint32_t t131 = gm_l16;
                            void * t132 = gm_l5;
                            gm_ttggq7ng4kp3p t133;
                            GM_ST(uint32_t, (uint8_t *)&t133 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t133 + 0), t131);
                            GM_ST(void *, ((uint8_t *)&t133 + 8), t132);
                            gm_trcmmd12cefb1 t134;
                            GM_ST(uint8_t, (uint8_t *)&t134 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t134 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t134 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t134 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t134 + 8), t133);
                            gm_b0_1 t135 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t130, &t134);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        gm_t88rcucg1b7uk t136 = gm_l17;
                        gm_b16_8 t137 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
                        void * t138 = gm_l18;
                        gm_tl874t2atnlh3 t139 = F.l4;
                        void * t140 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t136, t137, t138, t139);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l9 = t140;
                    }
gm_lb11:;
                    goto gm_lb5;
                }
gm_lb7:;
            }
            {
                {
                    uint8_t t141 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t142 = (uint8_t)(t141 == ((uint8_t)8ULL));
                    if (!t142) {
                        goto gm_lb13;
                    }
                    uint8_t t143 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 8));
                    gm_l20 = t143;
                    gm_t88rcucg1b7uk t144 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l60) + 8) + 4));
                    gm_l21 = t144;
                    void * t145 = gm_l3;
                    gm_t88rcucg1b7uk t146 = gm_l21;
                    gm_f_kind_jcnt4hm((void *)&gm_l61, t145, GM_CONV(gm_csguankko4lmhd, t146));
                    {
                        {
                            {
                                {
                                    uint8_t t147 = GM_LD(uint8_t, (((uint8_t *)&gm_l61) + 0));
                                    uint8_t t148 = (uint8_t)(t147 == ((uint8_t)11ULL));
                                    if (!t148) {
                                        goto gm_lb17;
                                    }
                                    gm_t88rcucg1b7uk t149 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l61) + 8) + 8));
                                    gm_l22 = t149;
                                    goto gm_lb16;
                                }
gm_lb17:;
                                {
                                    uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)&gm_l61) + 0));
                                    uint8_t t151 = (uint8_t)(t150 == ((uint8_t)20ULL));
                                    if (!t151) {
                                        goto gm_lb18;
                                    }
                                    gm_t88rcucg1b7uk t152 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l61) + 8) + 4));
                                    gm_l22 = t152;
                                    goto gm_lb16;
                                }
gm_lb18:;
                                goto gm_lb15;
                            }
gm_lb16:;
                            gm_t88rcucg1b7uk t153 = gm_l22;
                            gm_l10 = t153;
                            {
                                gm_t88rcucg1b7uk t154 = gm_l21;
                                void * t155 = gm_l5;
                                gm_tl874t2atnlh3 t156 = F.l4;
                                gm_tmun1frmr8p8u t157;
                                memset(&t157, 0, sizeof t157);
                                GM_ST(uint8_t, ((uint8_t *)&t157 + 0), ((uint8_t)17ULL));
                                GM_ST(void *, ((uint8_t *)&t157 + 8), t155);
                                void * t158 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t154, &t157, t156);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l24 = t158;
                            }
                            {
                                void * t159 = gm_l3;
                                uint8_t t160 = gm_l20;
                                gm_t88rcucg1b7uk t161 = gm_l22;
                                gm_t88rcucg1b7uk t162 = gm_f_slice_5dt9121((void *)NULL, cx, NULL, t159, t160, t161);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t163 = gm_l24;
                                gm_tao63pk3r18v5 t164;
                                GM_ST(uint8_t, (uint8_t *)&t164 + 25, 0);
                                GM_ST(uint16_t, (uint8_t *)&t164 + 26, 0);
                                GM_ST(uint32_t, (uint8_t *)&t164 + 28, 0);
                                GM_ST(void *, ((uint8_t *)&t164 + 0), t163);
                                GM_ST(void *, ((uint8_t *)&t164 + 8), ((void *)0));
                                GM_ST(void *, ((uint8_t *)&t164 + 16), ((void *)0));
                                GM_ST(uint8_t, ((uint8_t *)&t164 + 24), ((uint8_t)0));
                                gm_tl874t2atnlh3 t165 = F.l4;
                                gm_tmun1frmr8p8u t166;
                                GM_ST(uint8_t, (uint8_t *)&t166 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t166 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t166 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t166 + 40, 0);
                                GM_ST(uint64_t, (uint8_t *)&t166 + 48, 0);
                                GM_ST(uint64_t, (uint8_t *)&t166 + 56, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t166 + 0), ((uint8_t)20ULL));
                                GM_ST(gm_tao63pk3r18v5, ((uint8_t *)&t166 + 8), t164);
                                void * t167 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t162, &t166, t165);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l9 = t167;
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        {
                            F.ret = ((void *)0);
                            goto gm_fret;
                        }
gm_lb19:;
                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 346, 13);
                    }
gm_lb14:;
                    goto gm_lb5;
                }
gm_lb13:;
                {
                    uint8_t t168 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t169 = (uint8_t)(t168 == ((uint8_t)26ULL));
                    if (!t169) {
                        goto gm_lb20;
                    }
                    void * t170 = gm_l0;
                    void * t171 = GM_LD(void *, (((uint8_t *)t170) + 384));
                    gm_tl874t2atnlh3 t172 = F.l4;
                    void * t173 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t171, t172);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t173;
                    goto gm_fret;
                }
gm_lb20:;
                {
                    uint8_t t174 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t175 = (uint8_t)(t174 == ((uint8_t)12ULL));
                    if (!t175) {
                        goto gm_lb21;
                    }
                    gm_b16_8 t176 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l60) + 8));
                    gm_l25 = t176;
                    uint64_t t177 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                    uint8_t t178 = ((t177 == ((uint64_t)0ULL)));
                    if (t178) {
                        F.ret = ((void *)0);
                        goto gm_fret;
                    }
                    void * t179 = GM_LD(void *, ((uint8_t *)&gm_l25));
                    uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t180)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t180, gm_srclfnv05vuf0b8, 360, 19);
                    gm_t88rcucg1b7uk t181 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t179) + (uintptr_t)((uint64_t)0ULL) * 4));
                    gm_l26 = t181;
                    void * t182 = gm_l0;
                    gm_b16_8 t183 = gm_l25;
                    gm_tkn42u7na3t81 t184 = gm_f_tuple_elem_join_om8llaj((void *)NULL, cx, NULL, t182, t183);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l27 = t184;
                    {
                        {
                            uint8_t t185 = (uint8_t)((((uint8_t *)&gm_l27))[4] != 0);
                            if (!t185) {
                                goto gm_lb23;
                            }
                            gm_t88rcucg1b7uk t186 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l27));
                            gm_l28 = t186;
                            gm_t88rcucg1b7uk t187 = gm_l28;
                            gm_l26 = t187;
                            goto gm_lb22;
                        }
gm_lb23:;
                    }
gm_lb22:;
                    gm_l30 = ((uint64_t)1ULL);
                    uint64_t t188 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                    gm_l29 = t188;
                    {
                        for (;;) {
                            uint64_t t190 = gm_l30;
                            uint64_t t191 = gm_l29;
                            uint8_t t192 = (t190 < t191);
                            if (!t192) {
                                goto gm_lb24;
                            }
                            {
                                {
                                    {
                                        uint64_t t193 = gm_l30;
                                        gm_l31 = t193;
                                        {
                                            {
                                                {
                                                    {
                                                        uint8_t t194 = (uint8_t)((((uint8_t *)&gm_l27))[4] != 0);
                                                        if (t194) {
                                                            goto gm_lb32;
                                                        }
                                                        gm_l62 = ((uint8_t)1);
                                                        goto gm_lb31;
                                                    }
gm_lb32:;
                                                    {
                                                        gm_l62 = ((uint8_t)0);
                                                        goto gm_lb31;
                                                    }
gm_lb33:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 365, 20);
                                                }
gm_lb31:;
                                                uint8_t t195 = gm_l62;
                                                if (!t195) {
                                                    goto gm_lb30;
                                                }
                                                void * t196 = gm_l0;
                                                void * t197 = (void *)(((uint8_t *)t196) + 440);
                                                void * t198 = gm_l3;
                                                gm_t88rcucg1b7uk t199 = gm_l26;
                                                void * t200 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                                uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                                uint64_t t202 = gm_l31;
                                                gm_t88rcucg1b7uk t203 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t200) + (uintptr_t)t202 * 4));
                                                gm_t9qkh0rsooc8d t204 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t197, t198, t199, t203);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                gm_l64 = t204;
                                                {
                                                    {
                                                        uint8_t t205 = (uint8_t)!((((uint8_t *)&gm_l64))[0] != 0);
                                                        if (t205) {
                                                            goto gm_lb35;
                                                        }
                                                        gm_l63 = ((uint8_t)1);
                                                        goto gm_lb34;
                                                    }
gm_lb35:;
                                                    {
                                                        gm_l63 = ((uint8_t)0);
                                                        goto gm_lb34;
                                                    }
gm_lb36:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 365, 39);
                                                }
gm_lb34:;
                                                uint8_t t206 = gm_l63;
                                                if (!t206) {
                                                    goto gm_lb30;
                                                }
                                                void * t207 = gm_l0;
                                                void * t208 = (void *)(((uint8_t *)t207) + 440);
                                                void * t209 = gm_l0;
                                                void * t210 = GM_LD(void *, (((uint8_t *)t209) + 384));
                                                gm_t88rcucg1b7uk t211 = gm_l26;
                                                gm_t88rcucg1b7uk t212 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t208, t210, t211);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                gm_l32 = t212;
                                                void * t213 = gm_l0;
                                                void * t214 = (void *)(((uint8_t *)t213) + 440);
                                                void * t215 = gm_l0;
                                                void * t216 = GM_LD(void *, (((uint8_t *)t215) + 384));
                                                void * t217 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                                uint64_t t218 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                                uint64_t t219 = gm_l31;
                                                gm_t88rcucg1b7uk t220 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t217) + (uintptr_t)t219 * 4));
                                                gm_t88rcucg1b7uk t221 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t214, t216, t220);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                gm_l33 = t221;
                                                void * t222 = gm_l0;
                                                void * t223 = gm_l1;
                                                void * t224 = GM_LD(void *, (((uint8_t *)t223) + 56));
                                                gm_tl874t2atnlh3 t225 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t224) + 80));
                                                void * t226 = gm_l0;
                                                gm_t88rcucg1b7uk t227 = gm_l32;
                                                gm_b16_8 t228 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t226, t227);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                void * t229 = gm_l0;
                                                gm_t88rcucg1b7uk t230 = gm_l33;
                                                gm_b16_8 t231 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t229, t230);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                gm_t6j6smj7qoctu t232;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t232 + 0), t228);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t232 + 16), t231);
                                                gm_b16_8 t233 = gm_f_format_t00o2ec((void *)NULL, cx, NULL, &t232);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                gm_b16_8 t234 = GM_LD(gm_b16_8, ((uint8_t *)&t233));
                                                gm_b0_1 t235 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t222, t225, t234);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                void * t236 = gm_l0;
                                                void * t237 = GM_LD(void *, (((uint8_t *)t236) + 384));
                                                gm_tl874t2atnlh3 t238 = F.l4;
                                                void * t239 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t237, t238);
                                                if (gm_unw.kind) {
                                                    goto gm_ll189;
                                                }
                                                F.ret = t239;
                                                goto gm_fret;
                                            }
gm_lb30:;
                                        }
gm_lb29:;
                                        goto gm_lb27;
                                    }
gm_lb28:;
                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 364, 13);
                                }
gm_lb27:;
                            }
gm_lb26:;
                            uint64_t t240 = gm_l30;
                            uint64_t r241; bool o242 = __builtin_add_overflow(t240, ((uint64_t)1ULL), &r241);
                            uint64_t t243 = r241;
                            gm_l30 = t243;
                        }
                    }
                    goto gm_ls244;
gm_ll189:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb24; }
                        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb26; }
                    }
                    goto gm_lad;
gm_ls244:;
gm_lb24:;
                    void * t245 = gm_l0;
                    gm_t88rcucg1b7uk t246 = gm_l8;
                    gm_tl874t2atnlh3 t247 = F.l4;
                    uint32_t t248 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t245, t246, t247);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l34 = t248;
                    {
                        gm_trqfvmjtt4sij t249;
                        gm_f_list_vp1djv1_2((void *)&t249, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l35 = t249;
                    }
                    gm_l37 = ((uint64_t)0ULL);
                    uint64_t t250 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                    gm_l36 = t250;
                    {
                        for (;;) {
                            uint64_t t252 = gm_l37;
                            uint64_t t253 = gm_l36;
                            uint8_t t254 = (t252 < t253);
                            if (!t254) {
                                goto gm_lb37;
                            }
                            {
                                {
                                    {
                                        uint64_t t255 = gm_l37;
                                        gm_l38 = t255;
                                        {
                                            void * t256 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                            uint64_t t257 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                            uint64_t t258 = gm_l38;
                                            gm_t88rcucg1b7uk t259 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t256) + (uintptr_t)t258 * 4));
                                            gm_t88rcucg1b7uk t260 = gm_l8;
                                            uint32_t t261 = gm_l34;
                                            gm_tl874t2atnlh3 t262 = F.l4;
                                            gm_tmun1frmr8p8u t263;
                                            memset(&t263, 0, sizeof t263);
                                            GM_ST(uint8_t, ((uint8_t *)&t263 + 0), ((uint8_t)14ULL));
                                            GM_ST(uint32_t, ((uint8_t *)&t263 + 8), t261);
                                            void * t264 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t260, &t263, t262);
                                            if (gm_unw.kind) {
                                                goto gm_ll251;
                                            }
                                            uint64_t t265 = gm_l38;
                                            if (!((uint64_t)(t265) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srclfnv05vuf0b8, 375, 79);
                                            uint32_t t266 = (uint32_t)t265;
                                            gm_tbl8il92l97ut t267;
                                            GM_ST(uint32_t, (uint8_t *)&t267 + 12, 0);
                                            GM_ST(void *, ((uint8_t *)&t267 + 0), t264);
                                            GM_ST(uint32_t, ((uint8_t *)&t267 + 8), t266);
                                            gm_tl874t2atnlh3 t268 = F.l4;
                                            gm_tmun1frmr8p8u t269;
                                            memset(&t269, 0, sizeof t269);
                                            GM_ST(uint8_t, ((uint8_t *)&t269 + 0), ((uint8_t)18ULL));
                                            GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t269 + 8), t267);
                                            void * t270 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t259, &t269, t268);
                                            if (gm_unw.kind) {
                                                goto gm_ll251;
                                            }
                                            gm_l39 = t270;
                                        }
                                        {
                                            void * t271 = (void *)((uint8_t *)&F.l35);
                                            void * t272 = gm_l0;
                                            void * t273 = gm_l39;
                                            gm_t88rcucg1b7uk t274 = gm_l26;
                                            void * t275 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t272, t273, t274);
                                            if (gm_unw.kind) {
                                                goto gm_ll251;
                                            }
                                            gm_b0_1 t276 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t271, &(*(gm_th7vjdre624ls *)((uint8_t *)t275)));
                                            if (gm_unw.kind) {
                                                goto gm_ll251;
                                            }
                                        }
                                        goto gm_lb40;
                                    }
gm_lb41:;
                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 374, 13);
                                }
gm_lb40:;
                            }
gm_lb39:;
                            uint64_t t277 = gm_l37;
                            uint64_t r278; bool o279 = __builtin_add_overflow(t277, ((uint64_t)1ULL), &r278);
                            uint64_t t280 = r278;
                            gm_l37 = t280;
                        }
                    }
                    goto gm_ls281;
gm_ll251:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb37; }
                        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb39; }
                    }
                    goto gm_lad;
gm_ls281:;
gm_lb37:;
                    {
                        void * t282 = gm_l3;
                        uint64_t t283 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                        uint64_t t284 = (uint64_t)t283;
                        gm_t88rcucg1b7uk t285 = gm_l26;
                        gm_t88rcucg1b7uk t286 = gm_f_array_th8sdi3((void *)NULL, cx, NULL, t282, t284, t285);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t287 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
                        gm_tl874t2atnlh3 t288 = F.l4;
                        gm_tmun1frmr8p8u t289;
                        memset(&t289, 0, sizeof t289);
                        GM_ST(uint8_t, ((uint8_t *)&t289 + 0), ((uint8_t)35ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t289 + 8), t287);
                        void * t290 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t286, &t289, t288);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l40 = t290;
                    }
                    void * t291 = gm_l0;
                    void * t292 = gm_l1;
                    void * t293 = gm_l40;
                    void * t294 = gm_f_for_each_value_5qklbg7((void *)NULL, cx, NULL, t291, t292, t293);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l65 = t294;
                    uint8_t t295 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l65)) != 0);
                    if (t295) {
                        void * t296 = GM_LD(void *, ((uint8_t *)&gm_l65));
                        gm_l41 = t296;
                    } else {
                        F.ret = ((void *)0);
                        goto gm_fret;
                    }
                    {
                        gm_trqfvmjtt4sij t297;
                        gm_f_list_ir0h3tc_2((void *)&t297, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l42 = t297;
                    }
                    {
                        void * t298 = (void *)((uint8_t *)&F.l42);
                        uint32_t t299 = gm_l34;
                        void * t300 = gm_l5;
                        gm_ttggq7ng4kp3p t301;
                        GM_ST(uint32_t, (uint8_t *)&t301 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t301 + 0), t299);
                        GM_ST(void *, ((uint8_t *)&t301 + 8), t300);
                        gm_trcmmd12cefb1 t302;
                        GM_ST(uint8_t, (uint8_t *)&t302 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t302 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t302 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t302 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t302 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t302 + 8), t301);
                        gm_b0_1 t303 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t298, &t302);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t304 = (void *)((uint8_t *)&F.l42);
                        void * t305 = gm_l41;
                        gm_trcmmd12cefb1 t306;
                        GM_ST(uint8_t, (uint8_t *)&t306 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t306 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t306 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t306 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&t306 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t306 + 0), ((uint8_t)4ULL));
                        GM_ST(void *, ((uint8_t *)&t306 + 8), t305);
                        gm_b0_1 t307 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t304, &t306);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t308 = gm_l0;
                    void * t309 = GM_LD(void *, (((uint8_t *)t308) + 384));
                    gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)&F.l42));
                    gm_tl874t2atnlh3 t311 = F.l4;
                    void * t312 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t309, t310, t311);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t312;
                    goto gm_fret;
                }
gm_lb21:;
            }
            {
                {
                    uint8_t t313 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t314 = (uint8_t)(t313 == ((uint8_t)17ULL));
                    if (!t314) {
                        goto gm_lb42;
                    }
                    void * t315 = gm_l0;
                    void * t316 = GM_LD(void *, (((uint8_t *)t315) + 384));
                    gm_t88rcucg1b7uk t317 = gm_l8;
                    gm_thetuhtouve7f t318 = gm_f_range_of_dmmo768((void *)NULL, cx, NULL, t316, t317);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l66 = t318;
                    uint8_t t319 = (uint8_t)((((uint8_t *)&gm_l66))[8] != 0);
                    if (t319) {
                        gm_tbngattl1fo51 t320 = GM_LD(gm_tbngattl1fo51, ((uint8_t *)&gm_l66));
                        gm_l43 = t320;
                    } else {
                        F.ret = ((void *)0);
                        goto gm_fret;
                    }
                    void * t321 = gm_l3;
                    gm_t88rcucg1b7uk t322 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l43) + 4));
                    uint8_t t323 = gm_f_is_integer_8d4f9ek(t321, GM_CONV(gm_csguankko4lmhd, t322));
                    uint8_t t324 = (uint8_t)!t323;
                    if (t324) {
                        void * t325 = gm_l0;
                        void * t326 = gm_l1;
                        void * t327 = GM_LD(void *, (((uint8_t *)t326) + 56));
                        gm_tl874t2atnlh3 t328 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t327) + 80));
                        void * t329 = gm_l0;
                        gm_t88rcucg1b7uk t330 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l43) + 4));
                        gm_b16_8 t331 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t329, t330);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t332;
                        GM_ST(gm_b16_8, ((uint8_t *)&t332 + 0), t331);
                        gm_b16_8 t333 = gm_f_format_h1n6lc9((void *)NULL, cx, NULL, t332);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t334 = GM_LD(gm_b16_8, ((uint8_t *)&t333));
                        gm_b0_1 t335 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t325, t328, t334);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t336 = gm_l0;
                        void * t337 = GM_LD(void *, (((uint8_t *)t336) + 384));
                        gm_tl874t2atnlh3 t338 = F.l4;
                        void * t339 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t337, t338);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t339;
                        goto gm_fret;
                    }
                    void * t340 = gm_l0;
                    gm_t88rcucg1b7uk t341 = gm_l8;
                    gm_tl874t2atnlh3 t342 = F.l4;
                    uint32_t t343 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t340, t341, t342);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l44 = t343;
                    {
                        gm_t88rcucg1b7uk t344 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l43) + 4));
                        gm_t88rcucg1b7uk t345 = gm_l8;
                        uint32_t t346 = gm_l44;
                        gm_tl874t2atnlh3 t347 = F.l4;
                        gm_tmun1frmr8p8u t348;
                        memset(&t348, 0, sizeof t348);
                        GM_ST(uint8_t, ((uint8_t *)&t348 + 0), ((uint8_t)14ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t348 + 8), t346);
                        void * t349 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t345, &t348, t347);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tbl8il92l97ut t350;
                        GM_ST(uint32_t, (uint8_t *)&t350 + 12, 0);
                        GM_ST(void *, ((uint8_t *)&t350 + 0), t349);
                        GM_ST(uint32_t, ((uint8_t *)&t350 + 8), ((uint32_t)0ULL));
                        gm_tl874t2atnlh3 t351 = F.l4;
                        gm_tmun1frmr8p8u t352;
                        memset(&t352, 0, sizeof t352);
                        GM_ST(uint8_t, ((uint8_t *)&t352 + 0), ((uint8_t)18ULL));
                        GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t352 + 8), t350);
                        void * t353 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t344, &t352, t351);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l45 = t353;
                    }
                    {
                        gm_t88rcucg1b7uk t354 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l43) + 4));
                        gm_t88rcucg1b7uk t355 = gm_l8;
                        uint32_t t356 = gm_l44;
                        gm_tl874t2atnlh3 t357 = F.l4;
                        gm_tmun1frmr8p8u t358;
                        memset(&t358, 0, sizeof t358);
                        GM_ST(uint8_t, ((uint8_t *)&t358 + 0), ((uint8_t)14ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t358 + 8), t356);
                        void * t359 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t355, &t358, t357);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tbl8il92l97ut t360;
                        GM_ST(uint32_t, (uint8_t *)&t360 + 12, 0);
                        GM_ST(void *, ((uint8_t *)&t360 + 0), t359);
                        GM_ST(uint32_t, ((uint8_t *)&t360 + 8), ((uint32_t)1ULL));
                        gm_tl874t2atnlh3 t361 = F.l4;
                        gm_tmun1frmr8p8u t362;
                        memset(&t362, 0, sizeof t362);
                        GM_ST(uint8_t, ((uint8_t *)&t362 + 0), ((uint8_t)18ULL));
                        GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t362 + 8), t360);
                        void * t363 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t354, &t362, t361);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l46 = t363;
                    }
                    void * t364 = gm_l0;
                    void * t365 = gm_l1;
                    void * t366 = gm_l45;
                    void * t367 = gm_l46;
                    gm_t88rcucg1b7uk t368 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l43) + 4));
                    uint8_t t369 = GM_LD(uint8_t, ((uint8_t *)&gm_l43));
                    void * t370 = gm_f_range_loop_44fv3au((void *)NULL, cx, NULL, t364, t365, t366, t367, t368, t369);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l47 = t370;
                    {
                        gm_trqfvmjtt4sij t371;
                        gm_f_list_ir0h3tc_2((void *)&t371, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l48 = t371;
                    }
                    {
                        void * t372 = (void *)((uint8_t *)&F.l48);
                        uint32_t t373 = gm_l44;
                        void * t374 = gm_l5;
                        gm_ttggq7ng4kp3p t375;
                        GM_ST(uint32_t, (uint8_t *)&t375 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t375 + 0), t373);
                        GM_ST(void *, ((uint8_t *)&t375 + 8), t374);
                        gm_trcmmd12cefb1 t376;
                        GM_ST(uint8_t, (uint8_t *)&t376 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t376 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t376 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t376 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t376 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t376 + 8), t375);
                        gm_b0_1 t377 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t372, &t376);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t378 = (void *)((uint8_t *)&F.l48);
                        void * t379 = gm_l47;
                        gm_trcmmd12cefb1 t380;
                        GM_ST(uint8_t, (uint8_t *)&t380 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t380 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t380 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t380 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&t380 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t380 + 0), ((uint8_t)4ULL));
                        GM_ST(void *, ((uint8_t *)&t380 + 8), t379);
                        gm_b0_1 t381 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t378, &t380);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t382 = gm_l0;
                    void * t383 = GM_LD(void *, (((uint8_t *)t382) + 384));
                    gm_b16_8 t384 = GM_LD(gm_b16_8, ((uint8_t *)&F.l48));
                    gm_tl874t2atnlh3 t385 = F.l4;
                    void * t386 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t383, t384, t385);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t386;
                    goto gm_fret;
                }
gm_lb42:;
            }
            {
                {
                    F.ret = ((void *)0);
                    goto gm_fret;
                }
gm_lb43:;
                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 325, 5);
            }
        }
gm_lb5:;
    }
    {
        void * t387 = gm_l9;
        gm_t88rcucg1b7uk t388 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t387));
        gm_l49 = t388;
        void * t389 = gm_l3;
        gm_t88rcucg1b7uk t390 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t389);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l50 = t390;
        void * t391 = gm_l0;
        gm_t88rcucg1b7uk t392 = gm_l49;
        gm_tl874t2atnlh3 t393 = F.l4;
        uint32_t t394 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t391, t392, t393);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l51 = t394;
        void * t395 = gm_l0;
        gm_t88rcucg1b7uk t396 = gm_l50;
        gm_tl874t2atnlh3 t397 = F.l4;
        uint32_t t398 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t395, t396, t397);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l52 = t398;
        gm_closure t399 = ((gm_closure){(void *)gm_f_local_uqanlaq, (void *)&F.h, cx});
        gm_l53 = t399;
        gm_t88rcucg1b7uk t400 = gm_l50;
        gm_closure t401 = gm_l53;
        uint32_t t402 = gm_l51;
        gm_t88rcucg1b7uk t403 = gm_l49;
        gm_closure t404 = t401;
        gm_node *ccx405 = t404.cx;
        gm_node cn406; { gm_node *f = gm_find(cx, 587034433); if (f) { cn406 = *f; cn406.next = ccx405; ccx405 = &cn406; } }
        void * t407 = t404.code;
        void * t408;
        if (GM_PTR_TAGGED(t407)) {
            t408 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t407))(t402, GM_CONV(gm_csguankko4lmhd, t403));
        } else {
            t408 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t407)(t404.env, ccx405, NULL, t402, t403);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t409 = F.l4;
        gm_tmun1frmr8p8u t410;
        memset(&t410, 0, sizeof t410);
        GM_ST(uint8_t, ((uint8_t *)&t410 + 0), ((uint8_t)21ULL));
        GM_ST(void *, ((uint8_t *)&t410 + 8), t408);
        void * t411 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t400, &t410, t409);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l54 = t411;
        gm_t88rcucg1b7uk t412 = gm_l10;
        gm_closure t413 = gm_l53;
        uint32_t t414 = gm_l51;
        gm_t88rcucg1b7uk t415 = gm_l49;
        gm_closure t416 = t413;
        gm_node *ccx417 = t416.cx;
        gm_node cn418; { gm_node *f = gm_find(cx, 587034433); if (f) { cn418 = *f; cn418.next = ccx417; ccx417 = &cn418; } }
        void * t419 = t416.code;
        void * t420;
        if (GM_PTR_TAGGED(t419)) {
            t420 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t419))(t414, GM_CONV(gm_csguankko4lmhd, t415));
        } else {
            t420 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t419)(t416.env, ccx417, NULL, t414, t415);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t421 = gm_l53;
        uint32_t t422 = gm_l52;
        gm_t88rcucg1b7uk t423 = gm_l50;
        gm_closure t424 = t421;
        gm_node *ccx425 = t424.cx;
        gm_node cn426; { gm_node *f = gm_find(cx, 587034433); if (f) { cn426 = *f; cn426.next = ccx425; ccx425 = &cn426; } }
        void * t427 = t424.code;
        void * t428;
        if (GM_PTR_TAGGED(t427)) {
            t428 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t427))(t422, GM_CONV(gm_csguankko4lmhd, t423));
        } else {
            t428 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t427)(t424.env, ccx425, NULL, t422, t423);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tlcl4u558l6p5 t429;
        GM_ST(uint8_t, (uint8_t *)&t429 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t429 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t429 + 20, 0);
        GM_ST(void *, ((uint8_t *)&t429 + 0), t420);
        GM_ST(void *, ((uint8_t *)&t429 + 8), t428);
        GM_ST(uint8_t, ((uint8_t *)&t429 + 16), ((uint8_t)0));
        gm_tl874t2atnlh3 t430 = F.l4;
        gm_tmun1frmr8p8u t431;
        memset(&t431, 0, sizeof t431);
        GM_ST(uint8_t, ((uint8_t *)&t431 + 0), ((uint8_t)19ULL));
        GM_ST(gm_tlcl4u558l6p5, ((uint8_t *)&t431 + 8), t429);
        void * t432 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t412, &t431, t430);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l55 = t432;
        void * t433 = gm_l0;
        void * t434 = gm_l1;
        gm_t88rcucg1b7uk t435 = gm_l10;
        uint32_t t436 = gm_l52;
        gm_t88rcucg1b7uk t437 = gm_l50;
        void * t438 = gm_l54;
        void * t439 = gm_l55;
        void * t440 = gm_f_counting_loop_s4u2ugd((void *)NULL, cx, NULL, t433, t434, t435, t436, t437, t438, t439);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l56 = t440;
        gm_trqfvmjtt4sij t441;
        gm_f_list_ir0h3tc_2((void *)&t441, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l57 = t441;
        void * t442 = (void *)((uint8_t *)&F.l57);
        uint32_t t443 = gm_l51;
        void * t444 = gm_l9;
        gm_ttggq7ng4kp3p t445;
        GM_ST(uint32_t, (uint8_t *)&t445 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t445 + 0), t443);
        GM_ST(void *, ((uint8_t *)&t445 + 8), t444);
        gm_trcmmd12cefb1 t446;
        GM_ST(uint8_t, (uint8_t *)&t446 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t446 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t446 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t446 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t446 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t446 + 8), t445);
        gm_b0_1 t447 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t442, &t446);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t448 = (void *)((uint8_t *)&F.l57);
        uint32_t t449 = gm_l52;
        gm_t88rcucg1b7uk t450 = gm_l50;
        gm_tbci5ospk5nnn t451;
        gm_f_zero_s25l990((void *)&t451, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t452 = F.l4;
        gm_tmun1frmr8p8u t453;
        GM_ST(uint8_t, (uint8_t *)&t453 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t453 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t453 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t453 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t453 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t453 + 8), t451);
        void * t454 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t450, &t453, t452);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ttggq7ng4kp3p t455;
        GM_ST(uint32_t, (uint8_t *)&t455 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t455 + 0), t449);
        GM_ST(void *, ((uint8_t *)&t455 + 8), t454);
        gm_trcmmd12cefb1 t456;
        GM_ST(uint8_t, (uint8_t *)&t456 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t456 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t456 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t456 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t456 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t456 + 8), t455);
        gm_b0_1 t457 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t448, &t456);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t458 = (void *)((uint8_t *)&F.l57);
        void * t459 = gm_l56;
        gm_trcmmd12cefb1 t460;
        GM_ST(uint8_t, (uint8_t *)&t460 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t460 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t460 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t460 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t460 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t460 + 0), ((uint8_t)4ULL));
        GM_ST(void *, ((uint8_t *)&t460 + 8), t459);
        gm_b0_1 t461 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t458, &t460);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t462 = gm_l0;
        void * t463 = GM_LD(void *, (((uint8_t *)t462) + 384));
        gm_b16_8 t464 = GM_LD(gm_b16_8, ((uint8_t *)&F.l57));
        gm_tl874t2atnlh3 t465 = F.l4;
        void * t466 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t463, t464, t465);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t466;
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
__attribute__((aligned(4))) void * gm_f_for_loop_b6hjsbq(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_for_loop_b6hjsbq F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    gm_tl874t2atnlh3 gm_l2; /* span */
    uint8_t gm_l3; /* is_range */
    gm_ts6oqppjh0ba3 gm_l4; /* op */
    void * gm_l5; /* src */
    void * gm_l6; /* e */
    gm_ts6oqppjh0ba3 gm_l7; /* op */
    void * gm_l8; /* lhs */
    void * gm_l9; /* rhs */
    void * gm_l10; /* lo */
    void * gm_l11; /* hi */
    gm_t88rcucg1b7uk gm_l12; /* elem */
    gm_t10fqegjtup5b gm_l13; /* <tmp> */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_t88rcucg1b7uk gm_l16; /* t */
    gm_t2i8ne5ibd7v4 gm_l17; /* c */
    GM_STACK_CHECK(&F, 1349u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l18;
    void * gm_l19;
    void * gm_l20;
    gm_t8uadrbfpr7kk gm_l21;
    void * t18 = gm_l1;
    gm_tl874t2atnlh3 t19 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t18) + 104));
    gm_l2 = t19;
    gm_l3 = ((uint8_t)0);
    {
        {
            void * t20 = gm_l1;
            void * t21 = GM_LD(void *, (((uint8_t *)t20) + 56));
            uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)13ULL));
            if (!t23) {
                goto gm_lb2;
            }
            gm_ts6oqppjh0ba3 t24 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t21) + 8) + 8));
            gm_l4 = t24;
            gm_ts6oqppjh0ba3 t25 = gm_l4;
            gm_ts6oqppjh0ba3 t26;
            GM_ST(uint8_t, (uint8_t *)&t26 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)10ULL));
            gm_ts6oqppjh0ba3 t27;
            GM_ST(uint8_t, (uint8_t *)&t27 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)11ULL));
            gm_t9ldr1q5hn9fq t28;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t28 + 0), t26);
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t28 + 2), t27);
            uint8_t t29 = 0;
            if (gm_eqbqb4gb1d92(((uint8_t *)&t28) + 0, ((uint8_t *)&t25))) t29 = 1;
            if (gm_eqbqb4gb1d92(((uint8_t *)&t28) + 2, ((uint8_t *)&t25))) t29 = 1;
            uint8_t t30 = (uint8_t)(t29);
            gm_l3 = t30;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    uint8_t t31 = gm_l3;
    uint8_t t32 = (uint8_t)!t31;
    if (t32) {
        void * t33 = gm_l1;
        void * t34 = GM_LD(void *, (((uint8_t *)t33) + 56));
        {
            {
                uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)t34) + 8) + 0));
                uint8_t t36 = (uint8_t)(t35 == ((uint8_t)18ULL));
                if (!t36) {
                    goto gm_lb4;
                }
                gm_l18 = ((uint8_t)1);
                goto gm_lb3;
            }
gm_lb4:;
            {
                gm_l18 = ((uint8_t)0);
                goto gm_lb3;
            }
gm_lb5:;
            gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 196, 12);
        }
gm_lb3:;
        uint8_t t37 = gm_l18;
        if (t37) {
            void * t38 = gm_l0;
            void * t39 = gm_l1;
            void * t40 = gm_f_for_iterator_cc5qo7n((void *)NULL, cx, NULL, t38, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t40;
            goto gm_fret;
        }
        void * t41 = gm_l0;
        void * t42 = gm_l1;
        void * t43 = GM_LD(void *, (((uint8_t *)t42) + 56));
        gm_tkn42u7na3t81 t44;
        memset(&t44, 0, sizeof t44);
        void * t45 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t41, t43, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t45;
        {
            {
                void * t46 = gm_l0;
                void * t47 = gm_l1;
                void * t48 = gm_l5;
                void * t49 = gm_f_for_each_value_5qklbg7((void *)NULL, cx, NULL, t46, t47, t48);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l19 = t49;
                uint8_t t50 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l19)) != 0);
                if (!t50) {
                    goto gm_lb7;
                }
                void * t51 = GM_LD(void *, ((uint8_t *)&gm_l19));
                gm_l6 = t51;
                void * t52 = gm_l6;
                F.ret = t52;
                goto gm_fret;
            }
gm_lb7:;
        }
gm_lb6:;
        void * t53 = gm_l0;
        void * t54 = gm_l1;
        void * t55 = GM_LD(void *, (((uint8_t *)t54) + 56));
        gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t55) + 80));
        gm_b16_8 t57;
        GM_ST(void *, (uint8_t *)&t57, (void *)(gm_skue5huof65fj));
        GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(79));
        gm_b0_1 t58 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t53, t56, t57);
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
    {
        {
            void * t63 = gm_l1;
            void * t64 = GM_LD(void *, (((uint8_t *)t63) + 56));
            uint8_t t65 = GM_LD(uint8_t, ((((uint8_t *)t64) + 8) + 0));
            uint8_t t66 = (uint8_t)(t65 == ((uint8_t)13ULL));
            if (!t66) {
                goto gm_lb9;
            }
            gm_ts6oqppjh0ba3 t67 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t64) + 8) + 8));
            gm_l7 = t67;
            void * t68 = GM_LD(void *, (((((uint8_t *)t64) + 8) + 8) + 8));
            gm_l8 = t68;
            void * t69 = GM_LD(void *, (((((uint8_t *)t64) + 8) + 8) + 16));
            gm_l9 = t69;
            void * t70 = gm_l0;
            void * t71 = gm_l8;
            gm_tkn42u7na3t81 t72;
            memset(&t72, 0, sizeof t72);
            void * t73 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t70, t71, t72);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t73;
            void * t74 = gm_l0;
            void * t75 = gm_l9;
            gm_tkn42u7na3t81 t76;
            memset(&t76, 0, sizeof t76);
            void * t77 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t74, t75, t76);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t77;
            void * t78 = gm_l0;
            void * t79 = gm_l10;
            gm_t88rcucg1b7uk t80 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t79));
            void * t81 = gm_l11;
            gm_t88rcucg1b7uk t82 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t81));
            void * t83 = gm_l1;
            void * t84 = GM_LD(void *, (((uint8_t *)t83) + 56));
            gm_tl874t2atnlh3 t85 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t84) + 80));
            gm_b16_8 t86;
            GM_ST(void *, (uint8_t *)&t86, (void *)(gm_sp6ona76fn0di));
            GM_ST(uintptr_t, (uint8_t *)&t86 + 8, (uintptr_t)(12));
            gm_t88rcucg1b7uk t87 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t78, t80, t82, t85, t86);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l12 = t87;
            gm_t88rcucg1b7uk t88 = gm_l12;
            void * t89 = gm_l10;
            gm_t88rcucg1b7uk t90 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t89));
            void * t91 = gm_l11;
            gm_t88rcucg1b7uk t92 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t91));
            gm_t10fqegjtup5b t93;
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t93 + 0), t88);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t93 + 4), t90);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t93 + 8), t92);
            gm_l13 = t93;
            void * t94 = (void *)((uint8_t *)&gm_l13);
            uint64_t t95 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t96;
            GM_ST(void *, (uint8_t *)&t96, (void *)(((uint8_t *)t94 + (uintptr_t)((uint64_t)0ULL) * 4)));
            GM_ST(uintptr_t, (uint8_t *)&t96 + 8, (uintptr_t)(t95));
            gm_l14 = t96;
            gm_l15 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t97 = gm_l15;
                    uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    uint8_t t99 = (t97 < t98);
                    if (!t99) {
                        goto gm_lb10;
                    }
                    {
                        void * t100 = GM_LD(void *, ((uint8_t *)&gm_l14));
                        uint64_t t101 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        uint64_t t102 = gm_l15;
                        {
                            {
                                gm_t88rcucg1b7uk t103 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t100) + (uintptr_t)t102 * 4));
                                gm_l16 = t103;
                                {
                                    {
                                        {
                                            void * t104 = gm_l0;
                                            void * t105 = (void *)(((uint8_t *)t104) + 440);
                                            void * t106 = gm_l0;
                                            void * t107 = GM_LD(void *, (((uint8_t *)t106) + 384));
                                            void * t108 = (void *)(((uint8_t *)t107) + 8);
                                            gm_t88rcucg1b7uk t109 = gm_l16;
                                            gm_t9qkh0rsooc8d t110;
                                            GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)1ULL));
                                            gm_f_set_fallback_s66n99d((void *)&gm_l21, (void *)NULL, cx, NULL, t105, t108, t109, t110);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        uint8_t t111 = (uint8_t)((((uint8_t *)&gm_l21))[16] != 0);
                                        if (!t111) {
                                            goto gm_lb16;
                                        }
                                        gm_t2i8ne5ibd7v4 t112 = GM_LD(gm_t2i8ne5ibd7v4, ((uint8_t *)&gm_l21));
                                        gm_l17 = t112;
                                        {
                                            void * t113 = gm_l0;
                                            void * t114 = GM_LD(void *, (((uint8_t *)t113) + 384));
                                            void * t115 = gm_l0;
                                            void * t116 = GM_LD(void *, (((uint8_t *)t115) + 384));
                                            void * t117 = gm_l1;
                                            void * t118 = GM_LD(void *, (((uint8_t *)t117) + 56));
                                            gm_tl874t2atnlh3 t119 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t118) + 80));
                                            gm_t88rcucg1b7uk t120 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l17));
                                            gm_tl874t2atnlh3 t121 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l17) + 4));
                                            gm_t4gut2c9fj1kt t122;
                                            gm_f_early_fallback_error_4lq49mb((void *)&t122, (void *)NULL, cx, NULL, t116, t119, t120, t121);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t123 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t114, &t122);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb10;
                                    }
gm_lb16:;
                                }
gm_lb15:;
                                goto gm_lb13;
                            }
gm_lb14:;
                            gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 206, 5);
                        }
gm_lb13:;
                    }
gm_lb12:;
                    uint64_t t124 = gm_l15;
                    uint64_t r125; bool o126 = __builtin_add_overflow(t124, ((uint64_t)1ULL), &r125);
                    uint64_t t127 = r125;
                    gm_l15 = t127;
                }
            }
gm_lb10:;
            {
                void * t128 = gm_l0;
                void * t129 = (void *)(((uint8_t *)t128) + 536);
                gm_t88rcucg1b7uk t130 = gm_l12;
                void * t131 = gm_l1;
                void * t132 = GM_LD(void *, (((uint8_t *)t131) + 56));
                gm_tl874t2atnlh3 t133 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t132) + 80));
                gm_b16_8 t134;
                GM_ST(void *, (uint8_t *)&t134, (void *)(gm_sl4ns6hobicht));
                GM_ST(uintptr_t, (uint8_t *)&t134 + 8, (uintptr_t)(5));
                gm_t91vm1g0k2rpm t135;
                GM_ST(uint16_t, (uint8_t *)&t135 + 34, 0);
                GM_ST(uint32_t, (uint8_t *)&t135 + 36, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t135 + 0), t130);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t135 + 4), t133);
                GM_ST(gm_b16_8, ((uint8_t *)&t135 + 16), t134);
                GM_ST(uint8_t, ((uint8_t *)&t135 + 32), ((uint8_t)1));
                GM_ST(uint8_t, ((uint8_t *)&t135 + 33), ((uint8_t)0));
                gm_tpm220j5qhjke t136;
                GM_ST(uint8_t, (uint8_t *)&t136 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t136 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t136 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t136 + 0), ((uint8_t)3ULL));
                GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t136 + 8), t135);
                gm_b0_1 t137 = gm_f_push_7koe9lk((void *)NULL, cx, NULL, t129, &t136);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t138 = gm_l0;
            void * t139 = gm_l1;
            void * t140 = gm_l10;
            void * t141 = gm_l11;
            gm_t88rcucg1b7uk t142 = gm_l12;
            gm_ts6oqppjh0ba3 t143 = gm_l7;
            uint8_t t144 = GM_LD(uint8_t, (((uint8_t *)&t143) + 0));
            uint8_t t145 = (uint8_t)((t144 == ((uint8_t)11ULL)));
            gm_ts6oqppjh0ba3 t146;
            GM_ST(uint8_t, (uint8_t *)&t146 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)11ULL));
            void * t147 = gm_f_range_loop_44fv3au((void *)NULL, cx, NULL, t138, t139, t140, t141, t142, t145);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t147;
            goto gm_fret;
            gm_l20 = ((void *)0);
            goto gm_lb8;
        }
gm_lb9:;
        void * t148 = gm_l0;
        void * t149 = GM_LD(void *, (((uint8_t *)t148) + 384));
        gm_tl874t2atnlh3 t150 = gm_l2;
        void * t151 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t149, t150);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t151;
        goto gm_fret;
        gm_l20 = ((void *)0);
    }
gm_lb8:;
    void * t152 = gm_l20;
    F.ret = t152;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_in_expr_su8ofmp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint8_t a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_in_expr_su8ofmp F;
    void * gm_l0; /* cx */
    void * gm_l1; /* checked */
    void * gm_l2; /* container */
    uint8_t gm_l3; /* negated */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    void * gm_l6; /* elem */
    gm_ts6oqppjh0ba3 gm_l7; /* op */
    void * gm_l8; /* lhs */
    void * gm_l9; /* rhs */
    void * gm_l10; /* lo */
    void * gm_l11; /* hi */
    gm_t88rcucg1b7uk gm_l12; /* ty */
    gm_b16_8 gm_l13; /* elems */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    uint8_t gm_l17; /* inline */
    gm_b16_8 gm_l18; /* elems */
    gm_b16_8 gm_l19; /* elems */
    gm_t88rcucg1b7uk gm_l21; /* et */
    uint8_t gm_l22; /* wraps */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* i */
    void * gm_l26; /* v */
    gm_t88rcucg1b7uk gm_l27; /* vt */
    gm_t88rcucg1b7uk gm_l28; /* joined */
    gm_t88rcucg1b7uk gm_l31; /* jr */
    gm_b16_8 gm_l32; /* <tmp> */
    uint64_t gm_l33; /* <tmp> */
    void * gm_l34; /* v */
    void * gm_l35; /* m */
    gm_t88rcucg1b7uk gm_l36; /* mt */
    void * gm_l37; /* c */
    void * gm_l38; /* s */
    gm_t88rcucg1b7uk gm_l39; /* ct */
    gm_tbngattl1fo51 gm_l40; /* r */
    uint32_t gm_l41; /* t */
    void * gm_l43; /* lo */
    void * gm_l44; /* hi */
    gm_t88rcucg1b7uk gm_l45; /* item */
    gm_t88rcucg1b7uk gm_l46; /* e */
    gm_t88rcucg1b7uk gm_l47; /* e */
    gm_t88rcucg1b7uk gm_l48; /* e */
    gm_b16_8 gm_l49; /* es */
    gm_b16_8 gm_l50; /* es */
    gm_tkn42u7na3t81 gm_l51; /* joined */
    uint64_t gm_l52; /* <tmp> */
    uint64_t gm_l53; /* <tmp> */
    uint64_t gm_l54; /* k */
    gm_t88rcucg1b7uk gm_l55; /* a */
    gm_t88rcucg1b7uk gm_l56; /* b */
    gm_t88rcucg1b7uk gm_l57; /* j */
    uint32_t gm_l58; /* t */
    uint64_t gm_l61; /* <tmp> */
    uint64_t gm_l62; /* <tmp> */
    uint64_t gm_l63; /* k */
    void * gm_l64; /* field */
    gm_t88rcucg1b7uk gm_l65; /* jt */
    void * gm_l67; /* agg */
    gm_t88rcucg1b7uk gm_l68; /* rt */
    gm_t88rcucg1b7uk gm_l69; /* ri */
    gm_t88rcucg1b7uk gm_l70; /* et */
    GM_STACK_CHECK(&F, 5720u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l71;
    gm_tvsta7bc9agmp gm_l72;
    void * gm_l73;
    uint8_t gm_l74;
    uint8_t gm_l75;
    gm_t53at80pfdus3 gm_l76;
    uint8_t gm_l77;
    uint8_t gm_l78;
    gm_t53at80pfdus3 gm_l79;
    uint8_t gm_l80;
    gm_th2lqbo77pvsc gm_l81;
    uint8_t gm_l82;
    gm_th2lqbo77pvsc gm_l83;
    void * gm_l84;
    gm_thetuhtouve7f gm_l85;
    gm_t53at80pfdus3 gm_l86;
    gm_t53at80pfdus3 gm_l87;
    uint8_t gm_l88;
    uint8_t gm_l89;
    gm_t9qkh0rsooc8d gm_l90;
    uint8_t gm_l91;
    gm_th2lqbo77pvsc gm_l92;
    {
        void * t86 = gm_l0;
        void * t87 = GM_LD(void *, (((uint8_t *)t86) + 384));
        void * t88 = (void *)(((uint8_t *)t87) + 8);
        gm_l5 = t88;
        void * t89 = gm_l1;
        gm_l6 = t89;
        {
            {
                void * t90 = gm_l2;
                uint8_t t91 = GM_LD(uint8_t, ((((uint8_t *)t90) + 8) + 0));
                uint8_t t92 = (uint8_t)(t91 == ((uint8_t)13ULL));
                if (!t92) {
                    goto gm_lb2;
                }
                gm_ts6oqppjh0ba3 t93 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t90) + 8) + 8));
                gm_l7 = t93;
                void * t94 = GM_LD(void *, (((((uint8_t *)t90) + 8) + 8) + 8));
                gm_l8 = t94;
                void * t95 = GM_LD(void *, (((((uint8_t *)t90) + 8) + 8) + 16));
                gm_l9 = t95;
                gm_ts6oqppjh0ba3 t96 = gm_l7;
                gm_ts6oqppjh0ba3 t97;
                GM_ST(uint8_t, (uint8_t *)&t97 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)10ULL));
                gm_ts6oqppjh0ba3 t98;
                GM_ST(uint8_t, (uint8_t *)&t98 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)11ULL));
                gm_t9ldr1q5hn9fq t99;
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t99 + 0), t97);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t99 + 2), t98);
                uint8_t t100 = 0;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t99) + 0, ((uint8_t *)&t96))) t100 = 1;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t99) + 2, ((uint8_t *)&t96))) t100 = 1;
                uint8_t t101 = (uint8_t)(t100);
                if (!t101) {
                    goto gm_lb2;
                }
                void * t102 = gm_l0;
                void * t103 = gm_l8;
                void * t104 = gm_l6;
                gm_t88rcucg1b7uk t105 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t104));
                gm_tkn42u7na3t81 t106;
                GM_ST(uint8_t, (uint8_t *)&t106 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t106 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t106), t105);
                ((uint8_t *)&t106)[4] = 1;
                void * t107 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t102, t103, t106);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t107;
                void * t108 = gm_l0;
                void * t109 = gm_l9;
                void * t110 = gm_l6;
                gm_t88rcucg1b7uk t111 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t110));
                gm_tkn42u7na3t81 t112;
                GM_ST(uint8_t, (uint8_t *)&t112 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t112 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t112), t111);
                ((uint8_t *)&t112)[4] = 1;
                void * t113 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t108, t109, t112);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l11 = t113;
                void * t114 = gm_l0;
                void * t115 = gm_l6;
                gm_t88rcucg1b7uk t116 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t115));
                void * t117 = gm_l10;
                gm_t88rcucg1b7uk t118 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t117));
                gm_tl874t2atnlh3 t119 = gm_l4;
                gm_b16_8 t120;
                GM_ST(void *, (uint8_t *)&t120, (void *)(gm_su22guvkav5b5));
                GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(20));
                gm_t88rcucg1b7uk t121 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t114, t116, t118, t119, t120);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l12 = t121;
                void * t122 = gm_l0;
                gm_t88rcucg1b7uk t123 = gm_l12;
                void * t124 = gm_l11;
                gm_t88rcucg1b7uk t125 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t124));
                gm_tl874t2atnlh3 t126 = gm_l4;
                gm_b16_8 t127;
                GM_ST(void *, (uint8_t *)&t127, (void *)(gm_su22guvkav5b5));
                GM_ST(uintptr_t, (uint8_t *)&t127 + 8, (uintptr_t)(20));
                gm_t88rcucg1b7uk t128 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t122, t123, t125, t126, t127);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t129 = gm_l0;
                void * t130 = (void *)(((uint8_t *)t129) + 536);
                gm_t88rcucg1b7uk t131 = gm_l12;
                gm_tl874t2atnlh3 t132 = gm_l4;
                gm_t2i8ne5ibd7v4 t133;
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t133 + 0), t131);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t133 + 4), t132);
                gm_tpm220j5qhjke t134;
                GM_ST(uint8_t, (uint8_t *)&t134 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t134 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t134 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t134 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t134 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&t134 + 40, 0);
                GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)2ULL));
                GM_ST(gm_t2i8ne5ibd7v4, ((uint8_t *)&t134 + 8), t133);
                gm_b0_1 t135 = gm_f_push_7koe9lk((void *)NULL, cx, NULL, t130, &t134);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t136 = gm_l0;
                void * t137 = gm_l6;
                gm_b16_8 t138 = gm_f_empty_slice_vj3ckdj_2();
                gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)&t138));
                void * t140 = gm_l10;
                void * t141 = gm_l11;
                gm_t88rcucg1b7uk t142 = gm_l12;
                gm_ts6oqppjh0ba3 t143 = gm_l7;
                uint8_t t144 = GM_LD(uint8_t, (((uint8_t *)&t143) + 0));
                uint8_t t145 = (uint8_t)((t144 == ((uint8_t)11ULL)));
                uint8_t t146 = gm_l3;
                gm_tl874t2atnlh3 t147 = gm_l4;
                gm_ts6oqppjh0ba3 t148;
                GM_ST(uint8_t, (uint8_t *)&t148 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t148 + 0), ((uint8_t)11ULL));
                void * t149 = gm_f_range_test_tqcppmu((void *)NULL, cx, NULL, t136, t137, t139, t140, t141, t142, t145, t146, t147);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t149;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        {
            {
                void * t150 = gm_l2;
                uint8_t t151 = GM_LD(uint8_t, ((((uint8_t *)t150) + 8) + 0));
                uint8_t t152 = (uint8_t)(t151 == ((uint8_t)10ULL));
                if (!t152) {
                    goto gm_lb4;
                }
                gm_b16_8 t153 = GM_LD(gm_b16_8, ((((uint8_t *)t150) + 8) + 8));
                gm_l13 = t153;
                gm_b16_8 t154 = gm_l13;
                gm_b16_8 t155 = GM_LD(gm_b16_8, ((uint8_t *)&t154));
                uint8_t t156 = gm_f_has_spread_bndtpd6(t155);
                uint8_t t157 = (uint8_t)!t156;
                if (!t157) {
                    goto gm_lb4;
                }
                gm_l15 = ((uint64_t)0ULL);
                uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                gm_l14 = t158;
                {
                    for (;;) {
                        uint64_t t159 = gm_l15;
                        uint64_t t160 = gm_l14;
                        uint8_t t161 = (t159 < t160);
                        if (!t161) {
                            goto gm_lb5;
                        }
                        {
                            {
                                {
                                    uint64_t t162 = gm_l15;
                                    gm_l16 = t162;
                                    void * t163 = gm_l0;
                                    void * t164 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                    uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                    uint64_t t166 = gm_l16;
                                    void * t167 = (void *)((((uint8_t *)t164) + (uintptr_t)t166 * 144) + 40);
                                    void * t168 = gm_l6;
                                    gm_t88rcucg1b7uk t169 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t168));
                                    gm_f_is_pattern_operand_p51tban((void *)&gm_l72, (void *)NULL, cx, NULL, t163, t167, t169);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    {
                                        {
                                            uint8_t t170 = (uint8_t)((((uint8_t *)&gm_l72))[64] != 0);
                                            if (t170) {
                                                goto gm_lb11;
                                            }
                                            gm_l71 = ((uint8_t)0);
                                            goto gm_lb10;
                                        }
gm_lb11:;
                                        {
                                            gm_l71 = ((uint8_t)1);
                                            goto gm_lb10;
                                        }
gm_lb12:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 21, 16);
                                    }
gm_lb10:;
                                    uint8_t t171 = gm_l71;
                                    if (t171) {
                                        void * t172 = gm_l0;
                                        void * t173 = gm_l6;
                                        gm_b16_8 t174 = gm_l13;
                                        gm_b16_8 t175 = GM_LD(gm_b16_8, ((uint8_t *)&t174));
                                        uint8_t t176 = gm_l3;
                                        gm_tl874t2atnlh3 t177 = gm_l4;
                                        void * t178 = gm_f_in_patterns_mi6p7hb((void *)NULL, cx, NULL, t172, t173, t175, t176, t177);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t178;
                                        goto gm_fret;
                                    }
                                    goto gm_lb8;
                                }
gm_lb9:;
                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 20, 9);
                            }
gm_lb8:;
                        }
gm_lb7:;
                        uint64_t t179 = gm_l15;
                        uint64_t r180; bool o181 = __builtin_add_overflow(t179, ((uint64_t)1ULL), &r180);
                        uint64_t t182 = r180;
                        gm_l15 = t182;
                    }
                }
gm_lb5:;
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
        gm_l17 = ((uint8_t)0);
        {
            {
                void * t183 = gm_l2;
                uint8_t t184 = GM_LD(uint8_t, ((((uint8_t *)t183) + 8) + 0));
                uint8_t t185 = (uint8_t)(t184 == ((uint8_t)10ULL));
                if (!t185) {
                    goto gm_lb14;
                }
                gm_b16_8 t186 = GM_LD(gm_b16_8, ((((uint8_t *)t183) + 8) + 8));
                gm_l18 = t186;
                gm_b16_8 t187 = gm_l18;
                gm_b16_8 t188 = GM_LD(gm_b16_8, ((uint8_t *)&t187));
                uint8_t t189 = gm_f_has_spread_bndtpd6(t188);
                uint8_t t190 = (uint8_t)!t189;
                if (!t190) {
                    goto gm_lb14;
                }
                gm_l17 = ((uint8_t)1);
                goto gm_lb13;
            }
gm_lb14:;
        }
gm_lb13:;
    }
    {
        {
            {
                {
                    {
                        uint8_t t193 = gm_l17;
                        if (!t193) {
                            goto gm_lb16;
                        }
                        void * t194 = gm_l2;
                        uint8_t t195 = GM_LD(uint8_t, ((((uint8_t *)t194) + 8) + 0));
                        uint8_t t196 = (uint8_t)(t195 == ((uint8_t)10ULL));
                        if (!t196) {
                            goto gm_lb16;
                        }
                        gm_b16_8 t197 = GM_LD(gm_b16_8, ((((uint8_t *)t194) + 8) + 8));
                        gm_l19 = t197;
                        {
                            {
                                gm_trqfvmjtt4sij t199;
                                gm_f_list_s1kpkpr((void *)&t199, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ll192;
                                }
                                F.l20 = t199;
                                void * t200 = gm_l0;
                                void * t201 = (void *)(((uint8_t *)t200) + 440);
                                void * t202 = gm_l0;
                                void * t203 = GM_LD(void *, (((uint8_t *)t202) + 384));
                                void * t204 = gm_l6;
                                gm_t88rcucg1b7uk t205 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t204));
                                gm_t88rcucg1b7uk t206 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t201, t203, t205);
                                if (gm_unw.kind) {
                                    goto gm_ld198_1;
                                }
                                gm_l21 = t206;
                                void * t207 = gm_l5;
                                gm_t88rcucg1b7uk t208 = gm_l21;
                                gm_f_kind_jcnt4hm((void *)&gm_l76, t207, GM_CONV(gm_csguankko4lmhd, t208));
                                {
                                    {
                                        uint8_t t209 = GM_LD(uint8_t, (((uint8_t *)&gm_l76) + 0));
                                        uint8_t t210 = (uint8_t)(t209 == ((uint8_t)13ULL));
                                        if (!t210) {
                                            goto gm_lb19;
                                        }
                                        gm_l75 = ((uint8_t)1);
                                        goto gm_lb18;
                                    }
gm_lb19:;
                                    {
                                        uint8_t t211 = GM_LD(uint8_t, (((uint8_t *)&gm_l76) + 0));
                                        uint8_t t212 = (uint8_t)(t211 == ((uint8_t)14ULL));
                                        if (!t212) {
                                            goto gm_lb20;
                                        }
                                        gm_l75 = ((uint8_t)1);
                                        goto gm_lb18;
                                    }
gm_lb20:;
                                    {
                                        gm_l75 = ((uint8_t)0);
                                        goto gm_lb18;
                                    }
gm_lb21:;
                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 34, 18);
                                }
gm_lb18:;
                                uint8_t t213 = gm_l75;
                                if (t213) {
                                    void * t214 = gm_l5;
                                    gm_t88rcucg1b7uk t215 = gm_l21;
                                    uint8_t t216 = gm_f_has_infer_3o82a0b(t214, GM_CONV(gm_csguankko4lmhd, t215));
                                    uint8_t t217 = (uint8_t)!t216;
                                    gm_l74 = t217;
                                } else {
                                    gm_l74 = ((uint8_t)0);
                                }
                                uint8_t t218 = gm_l74;
                                gm_l22 = t218;
                                gm_l24 = ((uint64_t)0ULL);
                                uint64_t t219 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                gm_l23 = t219;
                                {
                                    for (;;) {
                                        uint64_t t220 = gm_l24;
                                        uint64_t t221 = gm_l23;
                                        uint8_t t222 = (t220 < t221);
                                        if (!t222) {
                                            goto gm_lb22;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t223 = gm_l24;
                                                    gm_l25 = t223;
                                                    void * t224 = gm_l0;
                                                    void * t225 = GM_LD(void *, ((uint8_t *)&gm_l19));
                                                    uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                                    uint64_t t227 = gm_l25;
                                                    void * t228 = (void *)((((uint8_t *)t225) + (uintptr_t)t227 * 144) + 40);
                                                    gm_t88rcucg1b7uk t229 = gm_l21;
                                                    gm_b0_1 t230 = gm_f_note_qualified_member_440fm4s((void *)NULL, cx, NULL, t224, t228, t229);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld198_1;
                                                    }
                                                    void * t231 = gm_l0;
                                                    void * t232 = GM_LD(void *, ((uint8_t *)&gm_l19));
                                                    uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                                    uint64_t t234 = gm_l25;
                                                    void * t235 = (void *)((((uint8_t *)t232) + (uintptr_t)t234 * 144) + 40);
                                                    void * t236 = gm_l6;
                                                    gm_t88rcucg1b7uk t237 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t236));
                                                    gm_tkn42u7na3t81 t238;
                                                    GM_ST(uint8_t, (uint8_t *)&t238 + 5, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t238 + 6, 0);
                                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t238), t237);
                                                    ((uint8_t *)&t238)[4] = 1;
                                                    void * t239 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t231, t235, t238);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld198_1;
                                                    }
                                                    gm_l26 = t239;
                                                    void * t240 = gm_l0;
                                                    void * t241 = (void *)(((uint8_t *)t240) + 440);
                                                    void * t242 = gm_l0;
                                                    void * t243 = GM_LD(void *, (((uint8_t *)t242) + 384));
                                                    void * t244 = gm_l26;
                                                    gm_t88rcucg1b7uk t245 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t244));
                                                    gm_t88rcucg1b7uk t246 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t241, t243, t245);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld198_1;
                                                    }
                                                    gm_l27 = t246;
                                                    {
                                                        {
                                                            uint8_t t247 = gm_l22;
                                                            if (!t247) {
                                                                goto gm_lb28;
                                                            }
                                                            gm_t88rcucg1b7uk t248 = gm_l27;
                                                            gm_t88rcucg1b7uk t249 = gm_l21;
                                                            uint8_t t250 = (!gm_eq9m6mvtmgde(((uint8_t *)&t248), ((uint8_t *)&t249)));
                                                            if (!t250) {
                                                                goto gm_lb28;
                                                            }
                                                            void * t251 = gm_l5;
                                                            gm_t88rcucg1b7uk t252 = gm_l27;
                                                            gm_f_kind_jcnt4hm((void *)&gm_l79, t251, GM_CONV(gm_csguankko4lmhd, t252));
                                                            {
                                                                {
                                                                    uint8_t t253 = GM_LD(uint8_t, (((uint8_t *)&gm_l79) + 0));
                                                                    uint8_t t254 = (uint8_t)(t253 == ((uint8_t)23ULL));
                                                                    if (!t254) {
                                                                        goto gm_lb30;
                                                                    }
                                                                    gm_l78 = ((uint8_t)1);
                                                                    goto gm_lb29;
                                                                }
gm_lb30:;
                                                                {
                                                                    gm_l78 = ((uint8_t)0);
                                                                    goto gm_lb29;
                                                                }
gm_lb31:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 39, 44);
                                                            }
gm_lb29:;
                                                            uint8_t t255 = gm_l78;
                                                            if (t255) {
                                                                gm_l77 = ((uint8_t)1);
                                                            } else {
                                                                void * t256 = gm_l0;
                                                                gm_t88rcucg1b7uk t257 = gm_l27;
                                                                gm_t88rcucg1b7uk t258 = gm_l21;
                                                                gm_f_coercion_steps_ibqvhta((void *)&gm_l81, (void *)NULL, cx, NULL, t256, t257, t258);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ld198_1;
                                                                }
                                                                {
                                                                    {
                                                                        uint8_t t259 = (uint8_t)((((uint8_t *)&gm_l81))[16] != 0);
                                                                        if (t259) {
                                                                            goto gm_lb33;
                                                                        }
                                                                        gm_l80 = ((uint8_t)0);
                                                                        goto gm_lb32;
                                                                    }
gm_lb33:;
                                                                    {
                                                                        gm_l80 = ((uint8_t)1);
                                                                        goto gm_lb32;
                                                                    }
gm_lb34:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 39, 73);
                                                                }
gm_lb32:;
                                                                uint8_t t260 = gm_l80;
                                                                gm_l77 = t260;
                                                            }
                                                            uint8_t t261 = gm_l77;
                                                            if (!t261) {
                                                                goto gm_lb28;
                                                            }
                                                            void * t262 = gm_l0;
                                                            void * t263 = gm_l26;
                                                            gm_t88rcucg1b7uk t264 = gm_l21;
                                                            void * t265 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t262, t263, t264);
                                                            if (gm_unw.kind) {
                                                                goto gm_ld198_1;
                                                            }
                                                            gm_l26 = t265;
                                                            goto gm_lb27;
                                                        }
gm_lb28:;
                                                    }
gm_lb27:;
                                                    void * t266 = (void *)((uint8_t *)&F.l20);
                                                    void * t267 = gm_l26;
                                                    gm_b0_1 t268 = gm_f_push_pf02nv6((void *)NULL, cx, NULL, t266, t267);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld198_1;
                                                    }
                                                    goto gm_lb25;
                                                }
gm_lb26:;
                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 35, 9);
                                            }
gm_lb25:;
                                        }
gm_lb24:;
                                        uint64_t t269 = gm_l24;
                                        uint64_t r270; bool o271 = __builtin_add_overflow(t269, ((uint64_t)1ULL), &r270);
                                        uint64_t t272 = r270;
                                        gm_l24 = t272;
                                    }
                                }
gm_lb22:;
                            }
                            {
                                void * t273 = gm_l0;
                                void * t274 = gm_l6;
                                gm_b16_8 t275 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                gm_b16_8 t276 = GM_LD(gm_b16_8, ((uint8_t *)&t275));
                                gm_t88rcucg1b7uk t277 = gm_f_join_members_97aedtg((void *)NULL, cx, NULL, t273, t274, t276);
                                if (gm_unw.kind) {
                                    goto gm_ld198_1;
                                }
                                gm_l28 = t277;
                                gm_t88rcucg1b7uk t278 = gm_l28;
                                void * t279 = gm_l6;
                                gm_t88rcucg1b7uk t280 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t279));
                                uint8_t t281 = (!gm_eq9m6mvtmgde(((uint8_t *)&t278), ((uint8_t *)&t280)));
                                if (t281) {
                                    void * t282 = gm_l0;
                                    void * t283 = gm_l6;
                                    gm_t88rcucg1b7uk t284 = gm_l28;
                                    void * t285 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t282, t283, t284);
                                    if (gm_unw.kind) {
                                        goto gm_ld198_1;
                                    }
                                    gm_l6 = t285;
                                }
                                gm_trqfvmjtt4sij t286;
                                gm_f_list_vp1djv1_2((void *)&t286, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ld198_1;
                                }
                                F.l29 = t286;
                                gm_trqfvmjtt4sij t287;
                                gm_f_list_nof7vfj((void *)&t287, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ld198_1;
                                }
                                F.l30 = t287;
                                void * t288 = gm_l0;
                                void * t289 = (void *)(((uint8_t *)t288) + 440);
                                void * t290 = gm_l0;
                                void * t291 = GM_LD(void *, (((uint8_t *)t290) + 384));
                                gm_t88rcucg1b7uk t292 = gm_l28;
                                gm_t88rcucg1b7uk t293 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t289, t291, t292);
                                if (gm_unw.kind) {
                                    goto gm_ld198_1;
                                }
                                gm_l31 = t293;
                                gm_b16_8 t294 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                gm_l32 = t294;
                                gm_l33 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t295 = gm_l33;
                                        uint64_t t296 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                        uint8_t t297 = (t295 < t296);
                                        if (!t297) {
                                            goto gm_lb35;
                                        }
                                        {
                                            void * t298 = GM_LD(void *, ((uint8_t *)&gm_l32));
                                            uint64_t t299 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                            uint64_t t300 = gm_l33;
                                            {
                                                {
                                                    void * t301 = GM_LD(void *, (((uint8_t *)t298) + (uintptr_t)t300 * 8));
                                                    gm_l34 = t301;
                                                    void * t302 = gm_l34;
                                                    gm_l35 = t302;
                                                    void * t303 = gm_l0;
                                                    void * t304 = (void *)(((uint8_t *)t303) + 440);
                                                    void * t305 = gm_l0;
                                                    void * t306 = GM_LD(void *, (((uint8_t *)t305) + 384));
                                                    void * t307 = gm_l35;
                                                    gm_t88rcucg1b7uk t308 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t307));
                                                    gm_t88rcucg1b7uk t309 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t304, t306, t308);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld198_1;
                                                    }
                                                    gm_l36 = t309;
                                                    {
                                                        {
                                                            gm_t88rcucg1b7uk t310 = gm_l36;
                                                            gm_t88rcucg1b7uk t311 = gm_l31;
                                                            uint8_t t312 = (!gm_eq9m6mvtmgde(((uint8_t *)&t310), ((uint8_t *)&t311)));
                                                            if (!t312) {
                                                                goto gm_lb41;
                                                            }
                                                            void * t313 = gm_l5;
                                                            gm_t88rcucg1b7uk t314 = gm_l36;
                                                            uint8_t t315 = gm_f_has_infer_3o82a0b(t313, GM_CONV(gm_csguankko4lmhd, t314));
                                                            uint8_t t316 = (uint8_t)!t315;
                                                            if (!t316) {
                                                                goto gm_lb41;
                                                            }
                                                            void * t317 = gm_l0;
                                                            gm_t88rcucg1b7uk t318 = gm_l36;
                                                            gm_t88rcucg1b7uk t319 = gm_l31;
                                                            gm_f_coercion_steps_ibqvhta((void *)&gm_l83, (void *)NULL, cx, NULL, t317, t318, t319);
                                                            if (gm_unw.kind) {
                                                                goto gm_ld198_1;
                                                            }
                                                            {
                                                                {
                                                                    uint8_t t320 = (uint8_t)((((uint8_t *)&gm_l83))[16] != 0);
                                                                    if (t320) {
                                                                        goto gm_lb43;
                                                                    }
                                                                    gm_l82 = ((uint8_t)0);
                                                                    goto gm_lb42;
                                                                }
gm_lb43:;
                                                                {
                                                                    gm_l82 = ((uint8_t)1);
                                                                    goto gm_lb42;
                                                                }
gm_lb44:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 52, 59);
                                                            }
gm_lb42:;
                                                            uint8_t t321 = gm_l82;
                                                            if (!t321) {
                                                                goto gm_lb41;
                                                            }
                                                            void * t322 = gm_l0;
                                                            void * t323 = gm_l35;
                                                            gm_t88rcucg1b7uk t324 = gm_l31;
                                                            void * t325 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t322, t323, t324);
                                                            if (gm_unw.kind) {
                                                                goto gm_ld198_1;
                                                            }
                                                            gm_l35 = t325;
                                                            goto gm_lb40;
                                                        }
gm_lb41:;
                                                    }
gm_lb40:;
                                                    void * t326 = gm_l0;
                                                    void * t327 = gm_l6;
                                                    gm_t88rcucg1b7uk t328 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t327));
                                                    void * t329 = gm_l35;
                                                    gm_t88rcucg1b7uk t330 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t329));
                                                    void * t331 = gm_l35;
                                                    gm_tl874t2atnlh3 t332 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t331) + 72));
                                                    gm_b16_8 t333;
                                                    GM_ST(void *, (uint8_t *)&t333, (void *)(gm_smdscldu1a8hg));
                                                    GM_ST(uintptr_t, (uint8_t *)&t333 + 8, (uintptr_t)(41));
                                                    gm_t88rcucg1b7uk t334 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t326, t328, t330, t332, t333);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld198_1;
                                                    }
                                                    void * t335 = (void *)((uint8_t *)&F.l29);
                                                    void * t336 = gm_l35;
                                                    gm_b0_1 t337 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t335, &(*(gm_th7vjdre624ls *)((uint8_t *)t336)));
                                                    if (gm_unw.kind) {
                                                        goto gm_ld198_1;
                                                    }
                                                    void * t338 = (void *)((uint8_t *)&F.l30);
                                                    void * t339 = gm_l35;
                                                    gm_t88rcucg1b7uk t340 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t339));
                                                    gm_b0_1 t341 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t338, t340);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld198_1;
                                                    }
                                                    goto gm_lb38;
                                                }
gm_lb39:;
                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 49, 9);
                                            }
gm_lb38:;
                                        }
gm_lb37:;
                                        uint64_t t342 = gm_l33;
                                        uint64_t r343; bool o344 = __builtin_add_overflow(t342, ((uint64_t)1ULL), &r343);
                                        uint64_t t345 = r343;
                                        gm_l33 = t345;
                                    }
                                }
gm_lb35:;
                            }
                            {
                                void * t346 = gm_l5;
                                gm_b16_8 t347 = GM_LD(gm_b16_8, ((uint8_t *)&F.l30));
                                gm_b16_8 t348 = GM_LD(gm_b16_8, ((uint8_t *)&t347));
                                gm_t88rcucg1b7uk t349 = gm_f_tuple_l3i6trt((void *)NULL, cx, NULL, t346, t348);
                                if (gm_unw.kind) {
                                    goto gm_ld198_1;
                                }
                                gm_b16_8 t350 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
                                void * t351 = gm_l2;
                                gm_tl874t2atnlh3 t352 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t351) + 80));
                                gm_tmun1frmr8p8u t353;
                                memset(&t353, 0, sizeof t353);
                                GM_ST(uint8_t, ((uint8_t *)&t353 + 0), ((uint8_t)34ULL));
                                GM_ST(gm_b16_8, ((uint8_t *)&t353 + 8), t350);
                                void * t354 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t349, &t353, t352);
                                if (gm_unw.kind) {
                                    goto gm_ld198_1;
                                }
                                gm_l73 = t354;
                            }
                        }
                        {
                            void * t355 = (void *)((uint8_t *)&F.l20);
                            gm_f_deinit_pal9hnf(t355);
                        }
                        goto gm_ls356;
gm_ld198_1:;
                        {
                            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
                            void * t357 = (void *)((uint8_t *)&F.l20);
                            gm_f_deinit_pal9hnf(t357);
                            gm_unw = gm_saved;
                        }
                        goto gm_ll192;
gm_ls356:;
gm_lb17:;
                    }
                    {
                        void * t358 = gm_l73;
                        gm_l37 = t358;
                        goto gm_lb15;
                    }
                }
                goto gm_ls359;
gm_ll192:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741839) { gm_unw.kind = GM_NONE; goto gm_lb16; }
                goto gm_ll191;
gm_ls359:;
gm_lb16:;
            }
            {
                void * t360 = gm_l0;
                void * t361 = gm_l2;
                gm_tkn42u7na3t81 t362;
                memset(&t362, 0, sizeof t362);
                void * t363 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t360, t361, t362);
                if (gm_unw.kind) {
                    goto gm_ll191;
                }
                gm_l37 = t363;
            }
        }
        goto gm_ls364;
gm_ll191:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741838) { gm_unw.kind = GM_NONE; goto gm_lb15; }
        goto gm_lad;
gm_ls364:;
gm_lb15:;
    }
    {
        void * t365 = gm_l37;
        gm_l37 = t365;
        {
            {
                void * t366 = gm_l0;
                void * t367 = gm_l37;
                void * t368 = gm_f_using_slice_792h6nm((void *)NULL, cx, NULL, t366, t367);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l84 = t368;
                uint8_t t369 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l84)) != 0);
                if (!t369) {
                    goto gm_lb46;
                }
                void * t370 = GM_LD(void *, ((uint8_t *)&gm_l84));
                gm_l38 = t370;
                void * t371 = gm_l38;
                gm_l37 = t371;
                goto gm_lb45;
            }
gm_lb46:;
            void * t372 = gm_l0;
            void * t373 = gm_l37;
            gm_th2lqbo77pvsc t374;
            memset(&t374, 0, sizeof t374);
            gm_b0_1 t375 = gm_f_note_embedded_read_65rhfav((void *)NULL, cx, NULL, t372, t373, &t374);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
gm_lb45:;
        void * t376 = gm_l0;
        void * t377 = (void *)(((uint8_t *)t376) + 440);
        void * t378 = gm_l0;
        void * t379 = GM_LD(void *, (((uint8_t *)t378) + 384));
        void * t380 = gm_l37;
        gm_t88rcucg1b7uk t381 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t380));
        gm_t88rcucg1b7uk t382 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t377, t379, t381);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l39 = t382;
        {
            {
                void * t383 = gm_l0;
                void * t384 = GM_LD(void *, (((uint8_t *)t383) + 384));
                gm_t88rcucg1b7uk t385 = gm_l39;
                gm_thetuhtouve7f t386 = gm_f_range_of_dmmo768((void *)NULL, cx, NULL, t384, t385);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l85 = t386;
                uint8_t t387 = (uint8_t)((((uint8_t *)&gm_l85))[8] != 0);
                if (!t387) {
                    goto gm_lb48;
                }
                gm_tbngattl1fo51 t388 = GM_LD(gm_tbngattl1fo51, ((uint8_t *)&gm_l85));
                gm_l40 = t388;
                void * t389 = gm_l0;
                void * t390 = gm_l6;
                gm_t88rcucg1b7uk t391 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t390));
                gm_t88rcucg1b7uk t392 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l40) + 4));
                gm_tl874t2atnlh3 t393 = gm_l4;
                gm_b16_8 t394;
                GM_ST(void *, (uint8_t *)&t394, (void *)(gm_sg8s3e7n1hsck));
                GM_ST(uintptr_t, (uint8_t *)&t394 + 8, (uintptr_t)(33));
                gm_t88rcucg1b7uk t395 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t389, t391, t392, t393, t394);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t396 = gm_l0;
                gm_t88rcucg1b7uk t397 = gm_l39;
                gm_tl874t2atnlh3 t398 = gm_l4;
                uint32_t t399 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t396, t397, t398);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l41 = t399;
                {
                    gm_trqfvmjtt4sij t400;
                    gm_f_list_ir0h3tc_2((void *)&t400, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l42 = t400;
                }
                {
                    void * t401 = (void *)((uint8_t *)&F.l42);
                    uint32_t t402 = gm_l41;
                    void * t403 = gm_l37;
                    gm_ttggq7ng4kp3p t404;
                    GM_ST(uint32_t, (uint8_t *)&t404 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t404 + 0), t402);
                    GM_ST(void *, ((uint8_t *)&t404 + 8), t403);
                    gm_trcmmd12cefb1 t405;
                    GM_ST(uint8_t, (uint8_t *)&t405 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t405 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t405 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t405 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t405 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t405 + 8), t404);
                    gm_b0_1 t406 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t401, &t405);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    gm_t88rcucg1b7uk t407 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l40) + 4));
                    gm_t88rcucg1b7uk t408 = gm_l39;
                    uint32_t t409 = gm_l41;
                    gm_tl874t2atnlh3 t410 = gm_l4;
                    gm_tmun1frmr8p8u t411;
                    memset(&t411, 0, sizeof t411);
                    GM_ST(uint8_t, ((uint8_t *)&t411 + 0), ((uint8_t)14ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t411 + 8), t409);
                    void * t412 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t408, &t411, t410);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tbl8il92l97ut t413;
                    GM_ST(uint32_t, (uint8_t *)&t413 + 12, 0);
                    GM_ST(void *, ((uint8_t *)&t413 + 0), t412);
                    GM_ST(uint32_t, ((uint8_t *)&t413 + 8), ((uint32_t)0ULL));
                    gm_tl874t2atnlh3 t414 = gm_l4;
                    gm_tmun1frmr8p8u t415;
                    memset(&t415, 0, sizeof t415);
                    GM_ST(uint8_t, ((uint8_t *)&t415 + 0), ((uint8_t)18ULL));
                    GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t415 + 8), t413);
                    void * t416 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t407, &t415, t414);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l43 = t416;
                }
                {
                    gm_t88rcucg1b7uk t417 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l40) + 4));
                    gm_t88rcucg1b7uk t418 = gm_l39;
                    uint32_t t419 = gm_l41;
                    gm_tl874t2atnlh3 t420 = gm_l4;
                    gm_tmun1frmr8p8u t421;
                    memset(&t421, 0, sizeof t421);
                    GM_ST(uint8_t, ((uint8_t *)&t421 + 0), ((uint8_t)14ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t421 + 8), t419);
                    void * t422 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t418, &t421, t420);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tbl8il92l97ut t423;
                    GM_ST(uint32_t, (uint8_t *)&t423 + 12, 0);
                    GM_ST(void *, ((uint8_t *)&t423 + 0), t422);
                    GM_ST(uint32_t, ((uint8_t *)&t423 + 8), ((uint32_t)1ULL));
                    gm_tl874t2atnlh3 t424 = gm_l4;
                    gm_tmun1frmr8p8u t425;
                    memset(&t425, 0, sizeof t425);
                    GM_ST(uint8_t, ((uint8_t *)&t425 + 0), ((uint8_t)18ULL));
                    GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t425 + 8), t423);
                    void * t426 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t417, &t425, t424);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l44 = t426;
                }
                void * t427 = gm_l0;
                void * t428 = gm_l6;
                gm_b16_8 t429 = GM_LD(gm_b16_8, ((uint8_t *)&F.l42));
                gm_b16_8 t430 = GM_LD(gm_b16_8, ((uint8_t *)&t429));
                void * t431 = gm_l43;
                void * t432 = gm_l44;
                gm_t88rcucg1b7uk t433 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l40) + 4));
                uint8_t t434 = GM_LD(uint8_t, ((uint8_t *)&gm_l40));
                uint8_t t435 = gm_l3;
                gm_tl874t2atnlh3 t436 = gm_l4;
                void * t437 = gm_f_range_test_tqcppmu((void *)NULL, cx, NULL, t427, t428, t430, t431, t432, t433, t434, t435, t436);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t437;
                goto gm_fret;
            }
gm_lb48:;
        }
gm_lb47:;
    }
    {
        void * t438 = gm_l6;
        gm_t88rcucg1b7uk t439 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t438));
        gm_l45 = t439;
        void * t440 = gm_l5;
        gm_t88rcucg1b7uk t441 = gm_l39;
        gm_f_kind_jcnt4hm((void *)&gm_l86, t440, GM_CONV(gm_csguankko4lmhd, t441));
        {
            {
                uint8_t t442 = GM_LD(uint8_t, (((uint8_t *)&gm_l86) + 0));
                uint8_t t443 = (uint8_t)(t442 == ((uint8_t)11ULL));
                if (!t443) {
                    goto gm_lb50;
                }
                gm_t88rcucg1b7uk t444 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l86) + 8) + 8));
                gm_l46 = t444;
                gm_t88rcucg1b7uk t445 = gm_l46;
                gm_l45 = t445;
                goto gm_lb49;
            }
gm_lb50:;
            {
                uint8_t t446 = GM_LD(uint8_t, (((uint8_t *)&gm_l86) + 0));
                uint8_t t447 = (uint8_t)(t446 == ((uint8_t)20ULL));
                if (!t447) {
                    goto gm_lb51;
                }
                gm_t88rcucg1b7uk t448 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l86) + 8) + 4));
                gm_l47 = t448;
                gm_t88rcucg1b7uk t449 = gm_l47;
                gm_l45 = t449;
                goto gm_lb49;
            }
gm_lb51:;
            {
                uint8_t t450 = GM_LD(uint8_t, (((uint8_t *)&gm_l86) + 0));
                uint8_t t451 = (uint8_t)(t450 == ((uint8_t)10ULL));
                if (!t451) {
                    goto gm_lb52;
                }
                gm_t88rcucg1b7uk t452 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l86) + 8) + 4));
                gm_l48 = t452;
                gm_t88rcucg1b7uk t453 = gm_l48;
                gm_l45 = t453;
                goto gm_lb49;
            }
gm_lb52:;
            {
                uint8_t t454 = GM_LD(uint8_t, (((uint8_t *)&gm_l86) + 0));
                uint8_t t455 = (uint8_t)(t454 == ((uint8_t)12ULL));
                if (!t455) {
                    goto gm_lb53;
                }
                gm_b16_8 t456 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l86) + 8));
                gm_l49 = t456;
                uint64_t t457 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                uint8_t t458 = (t457 > ((uint64_t)0ULL));
                if (t458) {
                    void * t459 = GM_LD(void *, ((uint8_t *)&gm_l49));
                    uint64_t t460 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                    gm_t88rcucg1b7uk t461 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t459) + (uintptr_t)((uint64_t)0ULL) * 4));
                    gm_l45 = t461;
                }
                goto gm_lb49;
            }
gm_lb53:;
            {
                uint8_t t462 = GM_LD(uint8_t, (((uint8_t *)&gm_l86) + 0));
                uint8_t t463 = (uint8_t)(t462 == ((uint8_t)26ULL));
                if (!t463) {
                    goto gm_lb54;
                }
                void * t464 = gm_l0;
                void * t465 = GM_LD(void *, (((uint8_t *)t464) + 384));
                gm_tl874t2atnlh3 t466 = gm_l4;
                void * t467 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t465, t466);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t467;
                goto gm_fret;
            }
gm_lb54:;
            {
                void * t468 = gm_l0;
                void * t469 = gm_l2;
                gm_tl874t2atnlh3 t470 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t469) + 80));
                void * t471 = gm_l0;
                gm_t88rcucg1b7uk t472 = gm_l39;
                gm_b16_8 t473 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t471, t472);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t474;
                GM_ST(gm_b16_8, ((uint8_t *)&t474 + 0), t473);
                gm_b16_8 t475 = gm_f_format_vc9g56o((void *)NULL, cx, NULL, t474);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t476 = GM_LD(gm_b16_8, ((uint8_t *)&t475));
                gm_b0_1 t477 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t468, t470, t476);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t478 = gm_l0;
                void * t479 = GM_LD(void *, (((uint8_t *)t478) + 384));
                gm_tl874t2atnlh3 t480 = gm_l4;
                void * t481 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t479, t480);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t481;
                goto gm_fret;
            }
gm_lb55:;
            gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 74, 5);
        }
gm_lb49:;
    }
    {
        {
            {
                void * t482 = gm_l5;
                gm_t88rcucg1b7uk t483 = gm_l39;
                gm_f_kind_jcnt4hm((void *)&gm_l87, t482, GM_CONV(gm_csguankko4lmhd, t483));
                uint8_t t484 = GM_LD(uint8_t, (((uint8_t *)&gm_l87) + 0));
                uint8_t t485 = (uint8_t)(t484 == ((uint8_t)12ULL));
                if (!t485) {
                    goto gm_lb57;
                }
                gm_b16_8 t486 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l87) + 8));
                gm_l50 = t486;
                uint64_t t487 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                uint8_t t488 = (t487 > ((uint64_t)0ULL));
                if (!t488) {
                    goto gm_lb57;
                }
                uint8_t t489 = gm_l17;
                uint8_t t490 = (uint8_t)!t489;
                if (!t490) {
                    goto gm_lb57;
                }
                void * t491 = gm_l0;
                gm_b16_8 t492 = gm_l50;
                gm_tkn42u7na3t81 t493 = gm_f_tuple_elem_join_om8llaj((void *)NULL, cx, NULL, t491, t492);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l51 = t493;
                gm_l53 = ((uint64_t)1ULL);
                uint64_t t494 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                gm_l52 = t494;
                {
                    for (;;) {
                        uint64_t t495 = gm_l53;
                        uint64_t t496 = gm_l52;
                        uint8_t t497 = (t495 < t496);
                        if (!t497) {
                            goto gm_lb58;
                        }
                        {
                            {
                                {
                                    uint64_t t498 = gm_l53;
                                    gm_l54 = t498;
                                    {
                                        {
                                            {
                                                {
                                                    uint8_t t499 = (uint8_t)((((uint8_t *)&gm_l51))[4] != 0);
                                                    if (t499) {
                                                        goto gm_lb66;
                                                    }
                                                    gm_l88 = ((uint8_t)1);
                                                    goto gm_lb65;
                                                }
gm_lb66:;
                                                {
                                                    gm_l88 = ((uint8_t)0);
                                                    goto gm_lb65;
                                                }
gm_lb67:;
                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 91, 16);
                                            }
gm_lb65:;
                                            uint8_t t500 = gm_l88;
                                            if (!t500) {
                                                goto gm_lb64;
                                            }
                                            void * t501 = gm_l0;
                                            void * t502 = (void *)(((uint8_t *)t501) + 440);
                                            void * t503 = gm_l5;
                                            gm_t88rcucg1b7uk t504 = gm_l45;
                                            void * t505 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                            uint64_t t506 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                            uint64_t t507 = gm_l54;
                                            gm_t88rcucg1b7uk t508 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t505) + (uintptr_t)t507 * 4));
                                            gm_t9qkh0rsooc8d t509 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t502, t503, t504, t508);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l90 = t509;
                                            {
                                                {
                                                    uint8_t t510 = (uint8_t)!((((uint8_t *)&gm_l90))[0] != 0);
                                                    if (t510) {
                                                        goto gm_lb69;
                                                    }
                                                    gm_l89 = ((uint8_t)1);
                                                    goto gm_lb68;
                                                }
gm_lb69:;
                                                {
                                                    gm_l89 = ((uint8_t)0);
                                                    goto gm_lb68;
                                                }
gm_lb70:;
                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 91, 35);
                                            }
gm_lb68:;
                                            uint8_t t511 = gm_l89;
                                            if (!t511) {
                                                goto gm_lb64;
                                            }
                                            void * t512 = gm_l0;
                                            void * t513 = (void *)(((uint8_t *)t512) + 440);
                                            void * t514 = gm_l0;
                                            void * t515 = GM_LD(void *, (((uint8_t *)t514) + 384));
                                            gm_t88rcucg1b7uk t516 = gm_l45;
                                            gm_t88rcucg1b7uk t517 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t513, t515, t516);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l55 = t517;
                                            void * t518 = gm_l0;
                                            void * t519 = (void *)(((uint8_t *)t518) + 440);
                                            void * t520 = gm_l0;
                                            void * t521 = GM_LD(void *, (((uint8_t *)t520) + 384));
                                            void * t522 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                            uint64_t t523 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                            uint64_t t524 = gm_l54;
                                            gm_t88rcucg1b7uk t525 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t522) + (uintptr_t)t524 * 4));
                                            gm_t88rcucg1b7uk t526 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t519, t521, t525);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l56 = t526;
                                            void * t527 = gm_l0;
                                            void * t528 = gm_l2;
                                            gm_tl874t2atnlh3 t529 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t528) + 80));
                                            void * t530 = gm_l0;
                                            gm_t88rcucg1b7uk t531 = gm_l55;
                                            gm_b16_8 t532 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t530, t531);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t533 = gm_l0;
                                            gm_t88rcucg1b7uk t534 = gm_l56;
                                            gm_b16_8 t535 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t533, t534);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_t6j6smj7qoctu t536;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t536 + 0), t532);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t536 + 16), t535);
                                            gm_b16_8 t537 = gm_f_format_ftgbk9j((void *)NULL, cx, NULL, &t536);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b16_8 t538 = GM_LD(gm_b16_8, ((uint8_t *)&t537));
                                            gm_b0_1 t539 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t527, t529, t538);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t540 = gm_l0;
                                            void * t541 = GM_LD(void *, (((uint8_t *)t540) + 384));
                                            gm_tl874t2atnlh3 t542 = gm_l4;
                                            void * t543 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t541, t542);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            F.ret = t543;
                                            goto gm_fret;
                                        }
gm_lb64:;
                                    }
gm_lb63:;
                                    goto gm_lb61;
                                }
gm_lb62:;
                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 90, 9);
                            }
gm_lb61:;
                        }
gm_lb60:;
                        uint64_t t544 = gm_l53;
                        uint64_t r545; bool o546 = __builtin_add_overflow(t544, ((uint64_t)1ULL), &r545);
                        uint64_t t547 = r545;
                        gm_l53 = t547;
                    }
                }
gm_lb58:;
                {
                    {
                        uint8_t t548 = (uint8_t)((((uint8_t *)&gm_l51))[4] != 0);
                        if (!t548) {
                            goto gm_lb72;
                        }
                        gm_t88rcucg1b7uk t549 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l51));
                        gm_l57 = t549;
                        gm_t88rcucg1b7uk t550 = gm_l57;
                        gm_l45 = t550;
                        void * t551 = gm_l0;
                        gm_t88rcucg1b7uk t552 = gm_l39;
                        gm_tl874t2atnlh3 t553 = gm_l4;
                        uint32_t t554 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t551, t552, t553);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l58 = t554;
                        {
                            gm_trqfvmjtt4sij t555;
                            gm_f_list_vp1djv1_2((void *)&t555, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l59 = t555;
                        }
                        {
                            gm_trqfvmjtt4sij t556;
                            gm_f_list_nof7vfj((void *)&t556, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l60 = t556;
                        }
                        gm_l62 = ((uint64_t)0ULL);
                        uint64_t t557 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                        gm_l61 = t557;
                        {
                            for (;;) {
                                uint64_t t558 = gm_l62;
                                uint64_t t559 = gm_l61;
                                uint8_t t560 = (t558 < t559);
                                if (!t560) {
                                    goto gm_lb73;
                                }
                                {
                                    {
                                        {
                                            uint64_t t561 = gm_l62;
                                            gm_l63 = t561;
                                            {
                                                void * t562 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                                uint64_t t563 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                                uint64_t t564 = gm_l63;
                                                gm_t88rcucg1b7uk t565 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t562) + (uintptr_t)t564 * 4));
                                                gm_t88rcucg1b7uk t566 = gm_l39;
                                                uint32_t t567 = gm_l58;
                                                gm_tl874t2atnlh3 t568 = gm_l4;
                                                gm_tmun1frmr8p8u t569;
                                                memset(&t569, 0, sizeof t569);
                                                GM_ST(uint8_t, ((uint8_t *)&t569 + 0), ((uint8_t)14ULL));
                                                GM_ST(uint32_t, ((uint8_t *)&t569 + 8), t567);
                                                void * t570 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t566, &t569, t568);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint64_t t571 = gm_l63;
                                                if (!((uint64_t)(t571) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srclfnv05vuf0b8, 104, 76);
                                                uint32_t t572 = (uint32_t)t571;
                                                gm_tbl8il92l97ut t573;
                                                GM_ST(uint32_t, (uint8_t *)&t573 + 12, 0);
                                                GM_ST(void *, ((uint8_t *)&t573 + 0), t570);
                                                GM_ST(uint32_t, ((uint8_t *)&t573 + 8), t572);
                                                gm_tl874t2atnlh3 t574 = gm_l4;
                                                gm_tmun1frmr8p8u t575;
                                                memset(&t575, 0, sizeof t575);
                                                GM_ST(uint8_t, ((uint8_t *)&t575 + 0), ((uint8_t)18ULL));
                                                GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t575 + 8), t573);
                                                void * t576 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t565, &t575, t574);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l64 = t576;
                                            }
                                            {
                                                void * t577 = (void *)((uint8_t *)&F.l59);
                                                void * t578 = gm_l0;
                                                void * t579 = gm_l64;
                                                gm_t88rcucg1b7uk t580 = gm_l57;
                                                void * t581 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t578, t579, t580);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b0_1 t582 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t577, &(*(gm_th7vjdre624ls *)((uint8_t *)t581)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            void * t583 = (void *)((uint8_t *)&F.l60);
                                            gm_t88rcucg1b7uk t584 = gm_l57;
                                            gm_b0_1 t585 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t583, t584);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb76;
                                        }
gm_lb77:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 103, 13);
                                    }
gm_lb76:;
                                }
gm_lb75:;
                                uint64_t t586 = gm_l62;
                                uint64_t r587; bool o588 = __builtin_add_overflow(t586, ((uint64_t)1ULL), &r587);
                                uint64_t t589 = r587;
                                gm_l62 = t589;
                            }
                        }
gm_lb73:;
                        void * t590 = gm_l5;
                        gm_b16_8 t591 = GM_LD(gm_b16_8, ((uint8_t *)&F.l60));
                        gm_b16_8 t592 = GM_LD(gm_b16_8, ((uint8_t *)&t591));
                        gm_t88rcucg1b7uk t593 = gm_f_tuple_l3i6trt((void *)NULL, cx, NULL, t590, t592);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l65 = t593;
                        {
                            gm_trqfvmjtt4sij t594;
                            gm_f_list_ir0h3tc_2((void *)&t594, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l66 = t594;
                        }
                        {
                            void * t595 = (void *)((uint8_t *)&F.l66);
                            uint32_t t596 = gm_l58;
                            void * t597 = gm_l37;
                            gm_ttggq7ng4kp3p t598;
                            GM_ST(uint32_t, (uint8_t *)&t598 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t598 + 0), t596);
                            GM_ST(void *, ((uint8_t *)&t598 + 8), t597);
                            gm_trcmmd12cefb1 t599;
                            GM_ST(uint8_t, (uint8_t *)&t599 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t599 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t599 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t599 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t599 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t599 + 8), t598);
                            gm_b0_1 t600 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t595, &t599);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            gm_t88rcucg1b7uk t601 = gm_l65;
                            gm_b16_8 t602 = GM_LD(gm_b16_8, ((uint8_t *)&F.l59));
                            gm_tl874t2atnlh3 t603 = gm_l4;
                            gm_tmun1frmr8p8u t604;
                            memset(&t604, 0, sizeof t604);
                            GM_ST(uint8_t, ((uint8_t *)&t604 + 0), ((uint8_t)34ULL));
                            GM_ST(gm_b16_8, ((uint8_t *)&t604 + 8), t602);
                            void * t605 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t601, &t604, t603);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l67 = t605;
                        }
                        gm_t88rcucg1b7uk t606 = gm_l65;
                        gm_b16_8 t607 = GM_LD(gm_b16_8, ((uint8_t *)&F.l66));
                        void * t608 = gm_l67;
                        gm_tl874t2atnlh3 t609 = gm_l4;
                        void * t610 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t606, t607, t608, t609);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l37 = t610;
                        goto gm_lb71;
                    }
gm_lb72:;
                }
gm_lb71:;
                goto gm_lb56;
            }
gm_lb57:;
        }
gm_lb56:;
    }
    {
        void * t611 = gm_l0;
        void * t612 = (void *)(((uint8_t *)t611) + 440);
        void * t613 = gm_l0;
        void * t614 = GM_LD(void *, (((uint8_t *)t613) + 384));
        void * t615 = gm_l6;
        gm_t88rcucg1b7uk t616 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t615));
        gm_t88rcucg1b7uk t617 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t612, t614, t616);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l68 = t617;
        void * t618 = gm_l0;
        void * t619 = (void *)(((uint8_t *)t618) + 440);
        void * t620 = gm_l0;
        void * t621 = GM_LD(void *, (((uint8_t *)t620) + 384));
        gm_t88rcucg1b7uk t622 = gm_l45;
        gm_t88rcucg1b7uk t623 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t619, t621, t622);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l69 = t623;
        {
            {
                gm_t88rcucg1b7uk t624 = gm_l68;
                gm_t88rcucg1b7uk t625 = gm_l69;
                uint8_t t626 = (!gm_eq9m6mvtmgde(((uint8_t *)&t624), ((uint8_t *)&t625)));
                if (!t626) {
                    goto gm_lb79;
                }
                void * t627 = gm_l5;
                gm_t88rcucg1b7uk t628 = gm_l68;
                uint8_t t629 = gm_f_has_infer_3o82a0b(t627, GM_CONV(gm_csguankko4lmhd, t628));
                uint8_t t630 = (uint8_t)!t629;
                if (!t630) {
                    goto gm_lb79;
                }
                void * t631 = gm_l5;
                gm_t88rcucg1b7uk t632 = gm_l69;
                uint8_t t633 = gm_f_has_infer_3o82a0b(t631, GM_CONV(gm_csguankko4lmhd, t632));
                uint8_t t634 = (uint8_t)!t633;
                if (!t634) {
                    goto gm_lb79;
                }
                void * t635 = gm_l0;
                gm_t88rcucg1b7uk t636 = gm_l68;
                gm_t88rcucg1b7uk t637 = gm_l69;
                gm_f_coercion_steps_ibqvhta((void *)&gm_l92, (void *)NULL, cx, NULL, t635, t636, t637);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    {
                        uint8_t t638 = (uint8_t)((((uint8_t *)&gm_l92))[16] != 0);
                        if (t638) {
                            goto gm_lb81;
                        }
                        gm_l91 = ((uint8_t)0);
                        goto gm_lb80;
                    }
gm_lb81:;
                    {
                        gm_l91 = ((uint8_t)1);
                        goto gm_lb80;
                    }
gm_lb82:;
                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 119, 77);
                }
gm_lb80:;
                uint8_t t639 = gm_l91;
                if (!t639) {
                    goto gm_lb79;
                }
                void * t640 = gm_l0;
                void * t641 = gm_l6;
                gm_t88rcucg1b7uk t642 = gm_l69;
                void * t643 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t640, t641, t642);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t643;
                goto gm_lb78;
            }
gm_lb79:;
        }
gm_lb78:;
        void * t644 = gm_l0;
        void * t645 = gm_l6;
        gm_t88rcucg1b7uk t646 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t645));
        gm_t88rcucg1b7uk t647 = gm_l45;
        gm_tl874t2atnlh3 t648 = gm_l4;
        gm_b16_8 t649;
        GM_ST(void *, (uint8_t *)&t649, (void *)(gm_sa4nk3mrdf2d0));
        GM_ST(uintptr_t, (uint8_t *)&t649 + 8, (uintptr_t)(35));
        gm_t88rcucg1b7uk t650 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t644, t646, t647, t648, t649);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t651 = gm_l0;
        void * t652 = (void *)(((uint8_t *)t651) + 440);
        void * t653 = gm_l0;
        void * t654 = GM_LD(void *, (((uint8_t *)t653) + 384));
        gm_t88rcucg1b7uk t655 = gm_l45;
        gm_t88rcucg1b7uk t656 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t652, t654, t655);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l70 = t656;
    }
    {
        {
            {
                void * t657 = gm_l5;
                gm_t88rcucg1b7uk t658 = gm_l70;
                uint8_t t659 = gm_f_has_infer_3o82a0b(t657, GM_CONV(gm_csguankko4lmhd, t658));
                uint8_t t660 = (uint8_t)!t659;
                if (!t660) {
                    goto gm_lb84;
                }
                void * t661 = gm_l5;
                gm_t88rcucg1b7uk t662 = gm_l70;
                uint8_t t663 = gm_f_is_error_8k27gd1(t661, GM_CONV(gm_csguankko4lmhd, t662));
                uint8_t t664 = (uint8_t)!t663;
                if (!t664) {
                    goto gm_lb84;
                }
                void * t665 = gm_l0;
                gm_t88rcucg1b7uk t666 = gm_l70;
                uint8_t t667 = gm_f_eq_allowed_d841u9b((void *)NULL, cx, NULL, t665, t666);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t668 = (uint8_t)!t667;
                if (!t668) {
                    goto gm_lb84;
                }
                void * t669 = gm_l0;
                gm_tl874t2atnlh3 t670 = gm_l4;
                void * t671 = gm_l0;
                gm_t88rcucg1b7uk t672 = gm_l70;
                gm_b16_8 t673 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t671, t672);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t674;
                GM_ST(gm_b16_8, ((uint8_t *)&t674 + 0), t673);
                gm_b16_8 t675 = gm_f_format_2bpp75h((void *)NULL, cx, NULL, t674);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t676 = GM_LD(gm_b16_8, ((uint8_t *)&t675));
                gm_b0_1 t677 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t669, t670, t676);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb83;
            }
gm_lb84:;
        }
gm_lb83:;
        void * t678 = gm_l5;
        gm_t88rcucg1b7uk t679 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t678);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t680 = gm_l6;
        void * t681 = gm_l37;
        uint8_t t682 = gm_l3;
        gm_tlcl4u558l6p5 t683;
        GM_ST(uint8_t, (uint8_t *)&t683 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t683 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t683 + 20, 0);
        GM_ST(void *, ((uint8_t *)&t683 + 0), t680);
        GM_ST(void *, ((uint8_t *)&t683 + 8), t681);
        GM_ST(uint8_t, ((uint8_t *)&t683 + 16), t682);
        gm_tl874t2atnlh3 t684 = gm_l4;
        gm_tmun1frmr8p8u t685;
        memset(&t685, 0, sizeof t685);
        GM_ST(uint8_t, ((uint8_t *)&t685 + 0), ((uint8_t)44ULL));
        GM_ST(gm_tlcl4u558l6p5, ((uint8_t *)&t685 + 8), t683);
        void * t686 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t679, &t685, t684);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t686;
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
inline __attribute__((aligned(4))) void gm_f_increment_12n73t5(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_increment_12n73t5 F;
    uint32_t gm_l0; /* i */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* cur */
    void * gm_l4; /* next */
    GM_STACK_CHECK(&F, 503u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_t88rcucg1b7uk t2 = gm_l1;
        uint32_t t3 = gm_l0;
        gm_tl874t2atnlh3 t4 = gm_l2;
        gm_tmun1frmr8p8u t5;
        memset(&t5, 0, sizeof t5);
        GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)14ULL));
        GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t3);
        void * t6 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t2, &t5, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t6;
    }
    {
        gm_t88rcucg1b7uk t7 = gm_l1;
        gm_t9qkh0rsooc8d t8;
        GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)1ULL));
        gm_t88rcucg1b7uk t9 = gm_l1;
        uint32_t t10 = gm_l0;
        gm_tl874t2atnlh3 t11 = gm_l2;
        gm_ts6oqppjh0ba3 t12;
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t12 + 1), t8);
        gm_tmun1frmr8p8u t13;
        memset(&t13, 0, sizeof t13);
        GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)14ULL));
        GM_ST(uint32_t, ((uint8_t *)&t13 + 8), t10);
        void * t14 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t9, &t13, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t15 = gm_l1;
        gm_tbci5ospk5nnn t16;
        gm_f_one_08qg1op((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t17 = gm_l2;
        gm_tmun1frmr8p8u t18;
        GM_ST(uint8_t, (uint8_t *)&t18 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t18 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t18 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t18 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t18 + 8), t16);
        void * t19 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t15, &t18, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trl9d7m1k5lbd t20;
        GM_ST(uint16_t, (uint8_t *)&t20 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t20 + 4, 0);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t20 + 0), t12);
        GM_ST(void *, ((uint8_t *)&t20 + 8), t14);
        GM_ST(void *, ((uint8_t *)&t20 + 16), t19);
        gm_tl874t2atnlh3 t21 = gm_l2;
        gm_tmun1frmr8p8u t22;
        memset(&t22, 0, sizeof t22);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)29ULL));
        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t22 + 8), t20);
        void * t23 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t7, &t22, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t23;
    }
    {
        void * t24 = gm_l3;
        void * t25 = gm_l4;
        gm_t3mf58gv9kf3n t26;
        GM_ST(void *, ((uint8_t *)&t26 + 0), t24);
        GM_ST(void *, ((uint8_t *)&t26 + 8), t25);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 0), ((uint8_t)2ULL));
        GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 8), t26);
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
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_join_members_97aedtg(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_join_members_97aedtg F;
    void * gm_l0; /* cx */
    void * gm_l1; /* elem */
    gm_b16_8 gm_l2; /* members */
    void * gm_l3; /* tys */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    void * gm_l7; /* m */
    gm_t88rcucg1b7uk gm_l8; /* t */
    gm_t88rcucg1b7uk gm_l9; /* joined */
    gm_t88rcucg1b7uk gm_l10; /* jr */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_t88rcucg1b7uk gm_l13; /* t */
    gm_t88rcucg1b7uk gm_l14; /* r */
    GM_STACK_CHECK(&F, 743u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l15;
    uint8_t gm_l16;
    gm_th2lqbo77pvsc gm_l17;
    {
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 384));
        void * t21 = (void *)(((uint8_t *)t20) + 8);
        gm_l3 = t21;
        gm_trqfvmjtt4sij t22;
        gm_f_list_nof7vfj((void *)&t22, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t22;
        void * t23 = (void *)((uint8_t *)&F.l4);
        void * t24 = gm_l1;
        gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t24));
        gm_b0_1 t26 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t23, t25);
        if (gm_unw.kind) {
            goto gm_ld18_1;
        }
        gm_b16_8 t27 = gm_l2;
        gm_l5 = t27;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t28 = gm_l6;
                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t30 = (t28 < t29);
                if (!t30) {
                    goto gm_lb2;
                }
                {
                    void * t31 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t33 = gm_l6;
                    {
                        {
                            void * t34 = GM_LD(void *, (((uint8_t *)t31) + (uintptr_t)t33 * 8));
                            gm_l7 = t34;
                            void * t35 = gm_l0;
                            void * t36 = (void *)(((uint8_t *)t35) + 440);
                            void * t37 = gm_l0;
                            void * t38 = GM_LD(void *, (((uint8_t *)t37) + 384));
                            void * t39 = gm_l7;
                            gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t39));
                            gm_t88rcucg1b7uk t41 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t36, t38, t40);
                            if (gm_unw.kind) {
                                goto gm_ld18_1;
                            }
                            gm_l8 = t41;
                            void * t42 = gm_l3;
                            gm_t88rcucg1b7uk t43 = gm_l8;
                            uint8_t t44 = gm_f_has_infer_3o82a0b(t42, GM_CONV(gm_csguankko4lmhd, t43));
                            if (t44) {
                                gm_l15 = ((uint8_t)1);
                            } else {
                                void * t45 = gm_l3;
                                gm_t88rcucg1b7uk t46 = gm_l8;
                                uint8_t t47 = gm_f_is_error_8k27gd1(t45, GM_CONV(gm_csguankko4lmhd, t46));
                                gm_l15 = t47;
                            }
                            uint8_t t48 = gm_l15;
                            if (t48) {
                                void * t49 = gm_l1;
                                gm_t88rcucg1b7uk t50 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t49));
                                F.ret = t50;
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                goto gm_ld18_1;
                            }
                            void * t51 = (void *)((uint8_t *)&F.l4);
                            gm_t88rcucg1b7uk t52 = gm_l8;
                            gm_b0_1 t53 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t51, t52);
                            if (gm_unw.kind) {
                                goto gm_ld18_1;
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 139, 5);
                    }
gm_lb5:;
                }
gm_lb4:;
                uint64_t t54 = gm_l6;
                uint64_t r55; bool o56 = __builtin_add_overflow(t54, ((uint64_t)1ULL), &r55);
                uint64_t t57 = r55;
                gm_l6 = t57;
            }
        }
gm_lb2:;
        void * t58 = gm_l3;
        void * t59 = gm_l0;
        void * t60 = (void *)(((uint8_t *)t59) + 440);
        void * t61 = gm_l0;
        void * t62 = GM_LD(void *, (((uint8_t *)t61) + 384));
        void * t63 = gm_l1;
        gm_t88rcucg1b7uk t64 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t63));
        gm_t88rcucg1b7uk t65 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t60, t62, t64);
        if (gm_unw.kind) {
            goto gm_ld18_1;
        }
        uint8_t t66 = gm_f_has_infer_3o82a0b(t58, GM_CONV(gm_csguankko4lmhd, t65));
        if (t66) {
            void * t67 = gm_l1;
            gm_t88rcucg1b7uk t68 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t67));
            F.ret = t68;
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
            goto gm_ld18_1;
        }
        void * t69 = gm_l0;
        gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&t70));
        gm_t88rcucg1b7uk t72 = gm_f_join_type_cck70vp((void *)NULL, cx, NULL, t69, t71);
        if (gm_unw.kind) {
            goto gm_ld18_1;
        }
        gm_l9 = t72;
        void * t73 = gm_l0;
        void * t74 = (void *)(((uint8_t *)t73) + 440);
        void * t75 = gm_l0;
        void * t76 = GM_LD(void *, (((uint8_t *)t75) + 384));
        gm_t88rcucg1b7uk t77 = gm_l9;
        gm_t88rcucg1b7uk t78 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t74, t76, t77);
        if (gm_unw.kind) {
            goto gm_ld18_1;
        }
        gm_l10 = t78;
        gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_l11 = t79;
        gm_l12 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t80 = gm_l12;
                uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint8_t t82 = (t80 < t81);
                if (!t82) {
                    goto gm_lb7;
                }
                {
                    void * t83 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t85 = gm_l12;
                    {
                        {
                            gm_t88rcucg1b7uk t86 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t83) + (uintptr_t)t85 * 4));
                            gm_l13 = t86;
                            void * t87 = gm_l0;
                            void * t88 = (void *)(((uint8_t *)t87) + 440);
                            void * t89 = gm_l0;
                            void * t90 = GM_LD(void *, (((uint8_t *)t89) + 384));
                            gm_t88rcucg1b7uk t91 = gm_l13;
                            gm_t88rcucg1b7uk t92 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t88, t90, t91);
                            if (gm_unw.kind) {
                                goto gm_ld18_1;
                            }
                            gm_l14 = t92;
                            {
                                {
                                    gm_t88rcucg1b7uk t93 = gm_l14;
                                    gm_t88rcucg1b7uk t94 = gm_l10;
                                    uint8_t t95 = (!gm_eq9m6mvtmgde(((uint8_t *)&t93), ((uint8_t *)&t94)));
                                    if (!t95) {
                                        goto gm_lb13;
                                    }
                                    void * t96 = gm_l0;
                                    gm_t88rcucg1b7uk t97 = gm_l14;
                                    gm_t88rcucg1b7uk t98 = gm_l10;
                                    gm_f_coercion_steps_ibqvhta((void *)&gm_l17, (void *)NULL, cx, NULL, t96, t97, t98);
                                    if (gm_unw.kind) {
                                        goto gm_ld18_1;
                                    }
                                    {
                                        {
                                            uint8_t t99 = (uint8_t)((((uint8_t *)&gm_l17))[16] != 0);
                                            if (t99) {
                                                goto gm_lb15;
                                            }
                                            gm_l16 = ((uint8_t)1);
                                            goto gm_lb14;
                                        }
gm_lb15:;
                                        {
                                            gm_l16 = ((uint8_t)0);
                                            goto gm_lb14;
                                        }
gm_lb16:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 150, 28);
                                    }
gm_lb14:;
                                    uint8_t t100 = gm_l16;
                                    if (!t100) {
                                        goto gm_lb13;
                                    }
                                    void * t101 = gm_l1;
                                    gm_t88rcucg1b7uk t102 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t101));
                                    F.ret = t102;
                                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                    goto gm_ld18_1;
                                }
gm_lb13:;
                            }
gm_lb12:;
                            goto gm_lb10;
                        }
gm_lb11:;
                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 148, 5);
                    }
gm_lb10:;
                }
gm_lb9:;
                uint64_t t103 = gm_l12;
                uint64_t r104; bool o105 = __builtin_add_overflow(t103, ((uint64_t)1ULL), &r104);
                uint64_t t106 = r104;
                gm_l12 = t106;
            }
        }
gm_lb7:;
        gm_t88rcucg1b7uk t107 = gm_l9;
        F.ret = t107;
        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
        goto gm_ld18_1;
    }
    {
        void * t108 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_q21h982(t108);
    }
    goto gm_ls109;
gm_ld18_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t110 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_q21h982(t110);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls109:;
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
extern __attribute__((aligned(4))) void * gm_f_local_uqanlaq(void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) void * gm_f_local_v2g2tii(void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_loop_with_pattern_d8vl0mj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, void * a3, gm_b16_8 a4, void * a5) {
    struct gm_fr_loop_with_pattern_d8vl0mj F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    void * gm_l3; /* item */
    gm_b16_8 gm_l4; /* cond */
    void * gm_l5; /* step */
    gm_tl874t2atnlh3 gm_l6; /* span */
    gm_t08olq97rscn3 gm_l7; /* l */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_tl874t2atnlh3 gm_l13; /* sp */
    void * gm_l15; /* pat */
    gm_th2lqbo77pvsc gm_l16; /* label_name */
    gm_t08olq97rscn3 gm_l17; /* l */
    uint32_t gm_l18; /* id */
    void * gm_l19; /* body */
    void * gm_l21; /* m */
    void * gm_l23; /* lb */
    GM_STACK_CHECK(&F, 2110u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    void * t13 = gm_l1;
    gm_tl874t2atnlh3 t14 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t13) + 104));
    gm_l6 = t14;
    void * t15 = gm_l0;
    gm_b0_1 t16 = gm_f_push_scope_mu7j3lg((void *)NULL, cx, NULL, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            {
                void * t17 = gm_l1;
                uint8_t t18 = (uint8_t)((((uint8_t *)t17))[32] != 0);
                if (!t18) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&gm_l7), ((uint8_t *)t17), 32);
            }
            {
                void * t19 = gm_l0;
                gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
                gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l7) + 16));
                gm_ta6d02vm4prht t22;
                memset(&t22, 0, sizeof t22);
                GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)2ULL));
                gm_b0_1 t23 = gm_f_declare_3l5mhoj((void *)NULL, cx, NULL, t19, t20, &t22, t21);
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
        void * t24 = gm_l1;
        void * t25 = GM_LD(void *, (((uint8_t *)t24) + 40));
        uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t24) + 40) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t26, gm_srclfnv05vuf0b8, 280, 16);
        memmove(((uint8_t *)&F.l8), (((uint8_t *)t25) + (uintptr_t)((uint64_t)0ULL) * 64), 64);
    }
    void * t27 = gm_l1;
    uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t27) + 40) + 8));
    uint8_t t29 = (!(t28 == ((uint64_t)1ULL)));
    if (t29) {
        {
            gm_trqfvmjtt4sij t30;
            gm_f_list_ttksl9g((void *)&t30, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l9 = t30;
        }
        void * t31 = gm_l1;
        gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 40));
        gm_l10 = t32;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t33 = gm_l11;
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint8_t t35 = (t33 < t34);
                if (!t35) {
                    goto gm_lb3;
                }
                {
                    void * t36 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint64_t t38 = gm_l11;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l12), (((uint8_t *)t36) + (uintptr_t)t38 * 64), 64);
                            }
                            {
                                void * t39 = (void *)((uint8_t *)&F.l9);
                                gm_t1s75i08qtptd t40;
                                memset(&t40, 0, sizeof t40);
                                gm_tl874t2atnlh3 t41 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 48));
                                gm_tchftectkig9o t42 = GM_LD(gm_tchftectkig9o, ((uint8_t *)&F.l12));
                                gm_tadebv0hfcfqk t43;
                                GM_ST(uint32_t, (uint8_t *)&t43 + 116, 0);
                                GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t43 + 0), t40);
                                GM_ST(gm_tchftectkig9o, ((uint8_t *)&t43 + 40), t42);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t43 + 104), t41);
                                gm_b0_1 t44 = gm_f_push_l74t9rq((void *)NULL, cx, NULL, t39, &t43);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb6;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 283, 9);
                    }
gm_lb6:;
                }
gm_lb5:;
                uint64_t t45 = gm_l11;
                uint64_t r46; bool o47 = __builtin_add_overflow(t45, ((uint64_t)1ULL), &r46);
                uint64_t t48 = r46;
                gm_l11 = t48;
            }
        }
gm_lb3:;
        void * t49 = gm_l1;
        void * t50 = GM_LD(void *, (((uint8_t *)t49) + 40));
        uint64_t t51 = GM_LD(uint64_t, ((((uint8_t *)t49) + 40) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t51, gm_srclfnv05vuf0b8, 284, 25);
        gm_tl874t2atnlh3 t52 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t50) + (uintptr_t)((uint64_t)0ULL) * 64) + 48));
        void * t53 = gm_l1;
        void * t54 = GM_LD(void *, (((uint8_t *)t53) + 40));
        uint64_t t55 = GM_LD(uint64_t, ((((uint8_t *)t53) + 40) + 8));
        void * t56 = gm_l1;
        uint64_t t57 = GM_LD(uint64_t, ((((uint8_t *)t56) + 40) + 8));
        uint64_t r58; bool o59 = __builtin_sub_overflow(t57, ((uint64_t)1ULL), &r58);
        if (o59) gm_trap("integer overflow in `-`", gm_srclfnv05vuf0b8, 284, 48);
        uint64_t t60 = r58;
        if ((uintptr_t)t60 >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)t60, t55, gm_srclfnv05vuf0b8, 284, 41);
        gm_tl874t2atnlh3 t61 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t54) + (uintptr_t)t60 * 64) + 48));
        gm_tl874t2atnlh3 t62 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t52), GM_CONV(gm_cseahvg8v7p0vs, t61)));
        gm_l13 = t62;
        {
            void * t63 = gm_l1;
            void * t64 = GM_LD(void *, (((uint8_t *)t63) + 40));
            uint64_t t65 = GM_LD(uint64_t, ((((uint8_t *)t63) + 40) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t65, gm_srclfnv05vuf0b8, 285, 35);
            uint32_t t66 = GM_LD(uint32_t, (((uint8_t *)t64) + (uintptr_t)((uint64_t)0ULL) * 64));
            gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
            gm_tl874t2atnlh3 t68 = gm_l13;
            gm_t672h5ilhuiqu t69;
            GM_ST(uint8_t, (uint8_t *)&t69 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t69 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t69 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t69 + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&t69 + 32, 0);
            GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)9ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&t69 + 8), t67);
            gm_tchftectkig9o t70;
            GM_ST(uint32_t, (uint8_t *)&t70 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t70 + 60, 0);
            GM_ST(uint32_t, ((uint8_t *)&t70 + 0), t66);
            GM_ST(gm_t672h5ilhuiqu, ((uint8_t *)&t70 + 8), t69);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t70 + 48), t68);
            F.l8 = t70;
        }
    }
    {
        gm_trqfvmjtt4sij t71;
        gm_f_list_6l26q4a((void *)&t71, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t71;
    }
    void * t72 = gm_l0;
    void * t73 = (void *)((uint8_t *)&F.l8);
    gm_t88rcucg1b7uk t74 = gm_l2;
    void * t75 = (void *)((uint8_t *)&F.l14);
    gm_t9qkh0rsooc8d t76;
    GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)1ULL));
    void * t77 = gm_f_pattern_5gn6kid((void *)NULL, cx, NULL, t72, t73, t74, t76, t75);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l15 = t77;
    {
        {
            void * t78 = gm_l0;
            void * t79 = GM_LD(void *, (((uint8_t *)t78) + 384));
            void * t80 = (void *)(((uint8_t *)t79) + 8);
            gm_t88rcucg1b7uk t81 = gm_l2;
            uint8_t t82 = gm_f_is_error_8k27gd1(t80, GM_CONV(gm_csguankko4lmhd, t81));
            uint8_t t83 = (uint8_t)!t82;
            if (!t83) {
                goto gm_lb9;
            }
            void * t84 = gm_l0;
            void * t85 = GM_LD(void *, (((uint8_t *)t84) + 384));
            void * t86 = gm_l15;
            uint8_t t87 = gm_f_irrefutable_lpkmeii((void *)NULL, cx, NULL, t85, t86);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t88 = (uint8_t)!t87;
            if (!t88) {
                goto gm_lb9;
            }
            void * t89 = gm_l0;
            gm_tl874t2atnlh3 t90 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l8) + 48));
            gm_b16_8 t91;
            GM_ST(void *, (uint8_t *)&t91, (void *)(gm_so4k586t2v79t));
            GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(63));
            gm_b0_1 t92 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t89, t90, t91);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    void * t93 = gm_l0;
    void * t94 = (void *)((uint8_t *)&F.l14);
    gm_b0_1 t95 = gm_f_declare_binds_rk1ncsj((void *)NULL, cx, NULL, t93, t94);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memset(&gm_l16, 0, sizeof gm_l16);
    }
    {
        {
            {
                void * t96 = gm_l1;
                uint8_t t97 = (uint8_t)((((uint8_t *)t96))[32] != 0);
                if (!t97) {
                    goto gm_lb11;
                }
                memmove(((uint8_t *)&gm_l17), ((uint8_t *)t96), 32);
            }
            {
                gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l17));
                GM_ST(uint8_t, (uint8_t *)&gm_l16 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l16 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l16 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l16), t98);
                ((uint8_t *)&gm_l16)[16] = 1;
            }
            goto gm_lb10;
        }
gm_lb11:;
    }
gm_lb10:;
    {
        void * t99 = gm_l0;
        void * t100 = gm_l0;
        void * t101 = GM_LD(void *, (((uint8_t *)t100) + 384));
        void * t102 = (void *)(((uint8_t *)t101) + 8);
        gm_th2lqbo77pvsc t103 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l16));
        gm_t88rcucg1b7uk t104 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t102);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t1qr0p6kln6tf t105;
        GM_ST(uint8_t, (uint8_t *)&t105 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t105 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t105 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)1ULL));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t105 + 4), t104);
        uint32_t t106 = gm_f_new_label_3207tcb((void *)NULL, cx, NULL, t99, &t103, ((uint8_t)1), t105);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l18 = t106;
    }
    void * t107 = gm_l0;
    void * t108 = gm_l1;
    void * t109 = (void *)(((uint8_t *)t108) + 64);
    void * t110 = gm_f_block_q09sn1p((void *)NULL, cx, NULL, t107, t109, ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l19 = t110;
    {
        void * t111 = gm_l0;
        void * t112 = (void *)(((uint8_t *)t111) + 104);
        gm_te5gbhu3us3k4 t113;
        gm_f_pop_ruvva9t((void *)&t113, t112);
    }
    void * t114 = gm_l0;
    uint32_t t115 = gm_l18;
    uint8_t t116 = gm_f_forget_label_breaks_vl4mn72(t114, t115);
    void * t117 = gm_l0;
    gm_f_pop_scope_g5j7o4e(t117);
    {
        gm_trqfvmjtt4sij t118;
        gm_f_list_58nr42v_2((void *)&t118, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l20 = t118;
    }
    {
        void * t119 = (void *)((uint8_t *)&F.l20);
        void * t120 = gm_l15;
        void * t121 = gm_l19;
        gm_tbbqefuhv2r8h t122;
        GM_ST(void *, ((uint8_t *)&t122 + 0), t120);
        GM_ST(void *, ((uint8_t *)&t122 + 8), ((void *)0));
        GM_ST(void *, ((uint8_t *)&t122 + 16), t121);
        gm_b0_1 t123 = gm_f_push_bpovr2k_2((void *)NULL, cx, NULL, t119, &t122);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t124 = gm_l0;
        void * t125 = GM_LD(void *, (((uint8_t *)t124) + 384));
        void * t126 = (void *)(((uint8_t *)t125) + 8);
        gm_t88rcucg1b7uk t127 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t126);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t128 = gm_l3;
        gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
        gm_tkaapcii86udk t130;
        GM_ST(void *, ((uint8_t *)&t130 + 0), t128);
        GM_ST(gm_b16_8, ((uint8_t *)&t130 + 8), t129);
        gm_tl874t2atnlh3 t131 = gm_l6;
        gm_tmun1frmr8p8u t132;
        memset(&t132, 0, sizeof t132);
        GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)43ULL));
        GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t132 + 8), t130);
        void * t133 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t127, &t132, t131);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l21 = t133;
    }
    {
        gm_trqfvmjtt4sij t134;
        gm_f_list_ir0h3tc_2((void *)&t134, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l22 = t134;
    }
    {
        void * t135 = (void *)((uint8_t *)&F.l22);
        void * t136 = gm_l21;
        gm_trcmmd12cefb1 t137;
        GM_ST(uint8_t, (uint8_t *)&t137 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t137 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t137 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t137 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t137 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t137 + 0), ((uint8_t)4ULL));
        GM_ST(void *, ((uint8_t *)&t137 + 8), t136);
        gm_b0_1 t138 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t135, &t137);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)&F.l22));
        gm_tl874t2atnlh3 t140 = gm_l6;
        gm_tgabaikr08mjg t141;
        GM_ST(uint32_t, (uint8_t *)&t141 + 36, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t141 + 0), t139);
        GM_ST(void *, ((uint8_t *)&t141 + 16), ((void *)0));
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t141 + 24), t140);
        void * t142 = gm_f_new_dsbahke((void *)NULL, cx, NULL, &t141, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k1ci04hg3pd)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l23 = t142;
    }
    {
        void * t143 = gm_l0;
        void * t144 = GM_LD(void *, (((uint8_t *)t143) + 384));
        void * t145 = (void *)(((uint8_t *)t144) + 8);
        gm_t88rcucg1b7uk t146 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t145);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t147 = gm_l18;
        gm_b16_8 t148 = gm_l4;
        void * t149 = gm_l23;
        void * t150 = gm_l5;
        gm_t710lsrq1m8gk t151;
        GM_ST(uint32_t, (uint8_t *)&t151 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t151 + 0), t147);
        GM_ST(gm_b16_8, ((uint8_t *)&t151 + 8), t148);
        GM_ST(void *, ((uint8_t *)&t151 + 24), t149);
        GM_ST(void *, ((uint8_t *)&t151 + 32), t150);
        gm_tl874t2atnlh3 t152 = gm_l6;
        gm_tmun1frmr8p8u t153;
        GM_ST(uint8_t, (uint8_t *)&t153 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t153 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t153 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t153 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t153 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t153 + 0), ((uint8_t)47ULL));
        GM_ST(gm_t710lsrq1m8gk, ((uint8_t *)&t153 + 8), t151);
        void * t154 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t146, &t153, t152);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t154;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_note_qualified_member_440fm4s(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_note_qualified_member_440fm4s F;
    void * gm_l0; /* cx */
    void * gm_l1; /* m */
    gm_t88rcucg1b7uk gm_l2; /* et */
    void * gm_l3; /* base */
    gm_t08olq97rscn3 gm_l4; /* name */
    gm_t88rcucg1b7uk gm_l5; /* t */
    uint32_t gm_l6; /* adt */
    gm_t2p74ki8sl4an gm_l7; /* found */
    GM_STACK_CHECK(&F, 504u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l8;
    gm_tf5srh4mp4b3i gm_l9;
    gm_tkn42u7na3t81 gm_l10;
    gm_t53at80pfdus3 gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    gm_tf5srh4mp4b3i gm_l14;
    {
        {
            void * t12 = gm_l1;
            uint8_t t13 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)21ULL));
            if (!t14) {
                goto gm_lb2;
            }
            void * t15 = GM_LD(void *, ((((uint8_t *)t12) + 8) + 8));
            gm_l3 = t15;
            memmove(((uint8_t *)&gm_l4), (((((uint8_t *)t12) + 8) + 8) + 8), 32);
            void * t16 = gm_l0;
            void * t17 = gm_l3;
            gm_tf5srh4mp4b3i t18 = gm_f_module_of_n0d5f6n((void *)NULL, cx, NULL, t16, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t18;
            {
                {
                    uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l9))[8] != 0);
                    if (t19) {
                        goto gm_lb4;
                    }
                    gm_l8 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l8 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 423, 8);
            }
gm_lb3:;
            uint8_t t20 = gm_l8;
            if (t20) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            void * t21 = gm_l0;
            void * t22 = gm_l3;
            gm_tkn42u7na3t81 t23 = gm_f_type_of_name_oqtujpn((void *)NULL, cx, NULL, t21, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t23;
            uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l10))[4] != 0);
            if (t24) {
                gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l10));
                gm_l5 = t25;
            } else {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            {
                {
                    {
                        void * t26 = gm_l0;
                        void * t27 = GM_LD(void *, (((uint8_t *)t26) + 384));
                        void * t28 = (void *)(((uint8_t *)t27) + 8);
                        gm_t88rcucg1b7uk t29 = gm_l5;
                        gm_f_kind_jcnt4hm((void *)&gm_l11, t28, GM_CONV(gm_csguankko4lmhd, t29));
                    }
                    uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                    uint8_t t31 = (uint8_t)(t30 == ((uint8_t)17ULL));
                    if (!t31) {
                        goto gm_lb7;
                    }
                    uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&gm_l11) + 8));
                    gm_l6 = t32;
                    gm_t88rcucg1b7uk t33 = gm_l5;
                    gm_t88rcucg1b7uk t34 = gm_l2;
                    uint8_t t35 = (!gm_eq9m6mvtmgde(((uint8_t *)&t33), ((uint8_t *)&t34)));
                    if (t35) {
                        gm_l12 = ((uint8_t)1);
                    } else {
                        void * t36 = gm_l0;
                        uint32_t t37 = gm_l6;
                        gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                        gm_tf5srh4mp4b3i t39 = gm_f_type_member_94v4i31((void *)NULL, cx, NULL, t36, t37, t38);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l14 = t39;
                        {
                            {
                                uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l14))[8] != 0);
                                if (t40) {
                                    goto gm_lb9;
                                }
                                gm_l13 = ((uint8_t)0);
                                goto gm_lb8;
                            }
gm_lb9:;
                            {
                                gm_l13 = ((uint8_t)1);
                                goto gm_lb8;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 426, 23);
                        }
gm_lb8:;
                        uint8_t t41 = gm_l13;
                        gm_l12 = t41;
                    }
                    uint8_t t42 = gm_l12;
                    if (t42) {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    {
                        void * t43 = gm_l1;
                        gm_tl874t2atnlh3 t44 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t43) + 80));
                        void * t45 = gm_l1;
                        uint32_t t46 = GM_LD(uint32_t, (((uint8_t *)t45) + 80));
                        void * t47 = gm_l3;
                        uint32_t t48 = GM_LD(uint32_t, ((((uint8_t *)t47) + 80) + 4));
                        uint32_t t49 = GM_LD(uint32_t, ((((uint8_t *)&gm_l4) + 16) + 4));
                        gm_tl874t2atnlh3 t50;
                        GM_ST(uint32_t, ((uint8_t *)&t50 + 0), t46);
                        GM_ST(uint32_t, ((uint8_t *)&t50 + 4), t48);
                        GM_ST(uint32_t, ((uint8_t *)&t50 + 8), t49);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&gm_l7 + 0), t44);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&gm_l7 + 12), t50);
                    }
                    {
                        void * t51 = gm_l0;
                        void * t52 = GM_LD(void *, (((uint8_t *)t51) + 384));
                        gm_b16_8 t53 = GM_LD(gm_b16_8, (((uint8_t *)t52) + 2784));
                        gm_t2p74ki8sl4an t54 = GM_LD(gm_t2p74ki8sl4an, ((uint8_t *)&gm_l7));
                        uint8_t t55 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t53) + 8)); i++) if (gm_eq9opt703bs7(((uint8_t *)GM_LD(void *, ((uint8_t *)&t53))) + i * 24, ((uint8_t *)&t54))) { t55 = 1; break; }
                        uint8_t t56 = (uint8_t)(!t55);
                        if (t56) {
                            void * t57 = gm_l0;
                            void * t58 = GM_LD(void *, (((uint8_t *)t57) + 384));
                            void * t59 = (void *)(((uint8_t *)t58) + 2784);
                            gm_b0_1 t60 = gm_f_push_qmsa0in((void *)NULL, cx, NULL, t59, &(*(gm_t2p74ki8sl4an *)((uint8_t *)&gm_l7)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    goto gm_lb6;
                }
gm_lb7:;
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb6:;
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
__attribute__((aligned(4))) void * gm_f_range_loop_44fv3au(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, gm_t88rcucg1b7uk a4, uint8_t a5) {
    struct gm_fr_range_loop_44fv3au F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    void * gm_l2; /* lo */
    void * gm_l3; /* hi */
    gm_t88rcucg1b7uk gm_l4; /* elem */
    uint8_t gm_l5; /* inclusive */
    gm_t88rcucg1b7uk gm_l7; /* b */
    uint32_t gm_l8; /* hi_t */
    uint32_t gm_l9; /* i */
    gm_closure gm_l10; /* local */
    uint32_t gm_l12; /* going */
    void * gm_l13; /* at_end */
    void * gm_l17; /* step */
    void * gm_l19; /* lp */
    GM_STACK_CHECK(&F, 2365u);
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
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t2) + 104));
    F.l6 = t3;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 384));
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_t88rcucg1b7uk t7 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t7;
    void * t8 = gm_l0;
    gm_t88rcucg1b7uk t9 = gm_l4;
    gm_tl874t2atnlh3 t10 = F.l6;
    uint32_t t11 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t8, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t11;
    void * t12 = gm_l0;
    gm_t88rcucg1b7uk t13 = gm_l4;
    gm_tl874t2atnlh3 t14 = F.l6;
    uint32_t t15 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t12, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t15;
    gm_closure t16 = ((gm_closure){(void *)gm_f_local_v2g2tii, (void *)&F.h, cx});
    gm_l10 = t16;
    {
        gm_trqfvmjtt4sij t17;
        gm_f_list_ir0h3tc_2((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t17;
    }
    {
        void * t18 = (void *)((uint8_t *)&F.l11);
        uint32_t t19 = gm_l9;
        void * t20 = gm_l2;
        gm_ttggq7ng4kp3p t21;
        GM_ST(uint32_t, (uint8_t *)&t21 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t21 + 0), t19);
        GM_ST(void *, ((uint8_t *)&t21 + 8), t20);
        gm_trcmmd12cefb1 t22;
        GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t22 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t22 + 8), t21);
        gm_b0_1 t23 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t18, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t24 = (void *)((uint8_t *)&F.l11);
        uint32_t t25 = gm_l8;
        void * t26 = gm_l3;
        gm_ttggq7ng4kp3p t27;
        GM_ST(uint32_t, (uint8_t *)&t27 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t27 + 0), t25);
        GM_ST(void *, ((uint8_t *)&t27 + 8), t26);
        gm_trcmmd12cefb1 t28;
        GM_ST(uint8_t, (uint8_t *)&t28 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t28 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t28 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t28 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t28 + 8), t27);
        gm_b0_1 t29 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t24, &t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t30 = gm_l5;
    uint8_t t31 = (uint8_t)!t30;
    if (t31) {
        void * t32 = (void *)((uint8_t *)&F.l11);
        void * t33 = gm_l0;
        void * t34 = gm_l1;
        gm_t88rcucg1b7uk t35 = gm_l4;
        uint32_t t36 = gm_l9;
        gm_t88rcucg1b7uk t37 = gm_l4;
        gm_closure t38 = gm_l10;
        uint32_t t39 = gm_l8;
        gm_t88rcucg1b7uk t40 = gm_l4;
        gm_closure t41 = t38;
        gm_node *ccx42 = t41.cx;
        gm_node cn43; { gm_node *f = gm_find(cx, 587034433); if (f) { cn43 = *f; cn43.next = ccx42; ccx42 = &cn43; } }
        void * t44 = t41.code;
        void * t45;
        if (GM_PTR_TAGGED(t44)) {
            t45 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t44))(t39, GM_CONV(gm_csguankko4lmhd, t40));
        } else {
            t45 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t44)(t41.env, ccx42, NULL, t39, t40);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t46 = gm_l10;
        uint32_t t47 = gm_l9;
        gm_t88rcucg1b7uk t48 = gm_l4;
        gm_closure t49 = t46;
        gm_node *ccx50 = t49.cx;
        gm_node cn51; { gm_node *f = gm_find(cx, 587034433); if (f) { cn51 = *f; cn51.next = ccx50; ccx50 = &cn51; } }
        void * t52 = t49.code;
        void * t53;
        if (GM_PTR_TAGGED(t52)) {
            t53 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t52))(t47, GM_CONV(gm_csguankko4lmhd, t48));
        } else {
            t53 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t52)(t49.env, ccx50, NULL, t47, t48);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t54 = gm_f_counting_loop_s4u2ugd((void *)NULL, cx, NULL, t33, t34, t35, t36, t37, t45, t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trcmmd12cefb1 t55;
        GM_ST(uint8_t, (uint8_t *)&t55 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t55 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t55 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t55 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t55 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t55 + 0), ((uint8_t)4ULL));
        GM_ST(void *, ((uint8_t *)&t55 + 8), t54);
        gm_b0_1 t56 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t32, &t55);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t57 = gm_l0;
        void * t58 = GM_LD(void *, (((uint8_t *)t57) + 384));
        gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        gm_tl874t2atnlh3 t60 = F.l6;
        void * t61 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t58, t59, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t61;
        goto gm_fret;
    }
    void * t62 = gm_l0;
    gm_t88rcucg1b7uk t63 = gm_l7;
    gm_tl874t2atnlh3 t64 = F.l6;
    uint32_t t65 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t62, t63, t64);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t65;
    {
        void * t66 = (void *)((uint8_t *)&F.l11);
        uint32_t t67 = gm_l12;
        gm_t88rcucg1b7uk t68 = gm_l7;
        gm_closure t69 = gm_l10;
        uint32_t t70 = gm_l9;
        gm_t88rcucg1b7uk t71 = gm_l4;
        gm_ts6oqppjh0ba3 t72;
        GM_ST(uint8_t, (uint8_t *)&t72 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)11ULL));
        gm_closure t73 = t69;
        gm_node *ccx74 = t73.cx;
        gm_node cn75; { gm_node *f = gm_find(cx, 587034433); if (f) { cn75 = *f; cn75.next = ccx74; ccx74 = &cn75; } }
        void * t76 = t73.code;
        void * t77;
        if (GM_PTR_TAGGED(t76)) {
            t77 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t76))(t70, GM_CONV(gm_csguankko4lmhd, t71));
        } else {
            t77 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t76)(t73.env, ccx74, NULL, t70, t71);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t78 = gm_l10;
        uint32_t t79 = gm_l8;
        gm_t88rcucg1b7uk t80 = gm_l4;
        gm_closure t81 = t78;
        gm_node *ccx82 = t81.cx;
        gm_node cn83; { gm_node *f = gm_find(cx, 587034433); if (f) { cn83 = *f; cn83.next = ccx82; ccx82 = &cn83; } }
        void * t84 = t81.code;
        void * t85;
        if (GM_PTR_TAGGED(t84)) {
            t85 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t84))(t79, GM_CONV(gm_csguankko4lmhd, t80));
        } else {
            t85 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t84)(t81.env, ccx82, NULL, t79, t80);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trl9d7m1k5lbd t86;
        GM_ST(uint16_t, (uint8_t *)&t86 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t86 + 4, 0);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t86 + 0), t72);
        GM_ST(void *, ((uint8_t *)&t86 + 8), t77);
        GM_ST(void *, ((uint8_t *)&t86 + 16), t85);
        gm_tl874t2atnlh3 t87 = F.l6;
        gm_tmun1frmr8p8u t88;
        memset(&t88, 0, sizeof t88);
        GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)29ULL));
        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t88 + 8), t86);
        void * t89 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t68, &t88, t87);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ttggq7ng4kp3p t90;
        GM_ST(uint32_t, (uint8_t *)&t90 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t90 + 0), t67);
        GM_ST(void *, ((uint8_t *)&t90 + 8), t89);
        gm_trcmmd12cefb1 t91;
        GM_ST(uint8_t, (uint8_t *)&t91 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t91 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t91 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t91 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t91 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t91 + 8), t90);
        gm_b0_1 t92 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t66, &t91);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_t88rcucg1b7uk t93 = gm_l7;
        gm_closure t94 = gm_l10;
        uint32_t t95 = gm_l9;
        gm_t88rcucg1b7uk t96 = gm_l4;
        gm_closure t97 = t94;
        gm_node *ccx98 = t97.cx;
        gm_node cn99; { gm_node *f = gm_find(cx, 587034433); if (f) { cn99 = *f; cn99.next = ccx98; ccx98 = &cn99; } }
        void * t100 = t97.code;
        void * t101;
        if (GM_PTR_TAGGED(t100)) {
            t101 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t100))(t95, GM_CONV(gm_csguankko4lmhd, t96));
        } else {
            t101 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t100)(t97.env, ccx98, NULL, t95, t96);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t102 = gm_l10;
        uint32_t t103 = gm_l8;
        gm_t88rcucg1b7uk t104 = gm_l4;
        gm_closure t105 = t102;
        gm_node *ccx106 = t105.cx;
        gm_node cn107; { gm_node *f = gm_find(cx, 587034433); if (f) { cn107 = *f; cn107.next = ccx106; ccx106 = &cn107; } }
        void * t108 = t105.code;
        void * t109;
        if (GM_PTR_TAGGED(t108)) {
            t109 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t108))(t103, GM_CONV(gm_csguankko4lmhd, t104));
        } else {
            t109 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t108)(t105.env, ccx106, NULL, t103, t104);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tlcl4u558l6p5 t110;
        GM_ST(uint8_t, (uint8_t *)&t110 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t110 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t110 + 20, 0);
        GM_ST(void *, ((uint8_t *)&t110 + 0), t101);
        GM_ST(void *, ((uint8_t *)&t110 + 8), t109);
        GM_ST(uint8_t, ((uint8_t *)&t110 + 16), ((uint8_t)0));
        gm_tl874t2atnlh3 t111 = F.l6;
        gm_tmun1frmr8p8u t112;
        memset(&t112, 0, sizeof t112);
        GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)42ULL));
        GM_ST(gm_tlcl4u558l6p5, ((uint8_t *)&t112 + 8), t110);
        void * t113 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t93, &t112, t111);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t113;
    }
    {
        gm_trqfvmjtt4sij t114;
        gm_f_list_ir0h3tc_2((void *)&t114, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t114;
    }
    {
        void * t115 = (void *)((uint8_t *)&F.l14);
        gm_closure t116 = gm_l10;
        uint32_t t117 = gm_l12;
        gm_t88rcucg1b7uk t118 = gm_l7;
        gm_closure t119 = t116;
        gm_node *ccx120 = t119.cx;
        gm_node cn121; { gm_node *f = gm_find(cx, 587034433); if (f) { cn121 = *f; cn121.next = ccx120; ccx120 = &cn121; } }
        void * t122 = t119.code;
        void * t123;
        if (GM_PTR_TAGGED(t122)) {
            t123 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t122))(t117, GM_CONV(gm_csguankko4lmhd, t118));
        } else {
            t123 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t122)(t119.env, ccx120, NULL, t117, t118);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t124 = gm_l7;
        gm_tl874t2atnlh3 t125 = F.l6;
        gm_tmun1frmr8p8u t126;
        memset(&t126, 0, sizeof t126);
        GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)3ULL));
        GM_ST(uint8_t, ((uint8_t *)&t126 + 8), ((uint8_t)0));
        void * t127 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t124, &t126, t125);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t3mf58gv9kf3n t128;
        GM_ST(void *, ((uint8_t *)&t128 + 0), t123);
        GM_ST(void *, ((uint8_t *)&t128 + 8), t127);
        gm_trcmmd12cefb1 t129;
        GM_ST(uint8_t, (uint8_t *)&t129 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t129 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t129 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t129 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t129 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t129 + 8), t128);
        gm_b0_1 t130 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t115, &t129);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_trqfvmjtt4sij t131;
        gm_f_list_ir0h3tc_2((void *)&t131, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l15 = t131;
    }
    {
        void * t132 = (void *)((uint8_t *)&F.l15);
        uint32_t t133 = gm_l9;
        gm_t88rcucg1b7uk t134 = gm_l4;
        gm_tl874t2atnlh3 t135 = F.l6;
        gm_trcmmd12cefb1 t136;
        gm_f_increment_12n73t5((void *)&t136, (void *)NULL, cx, NULL, t133, t134, t135);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t137 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t132, &t136);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_trqfvmjtt4sij t138;
        gm_f_list_v5d1o9b_2((void *)&t138, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l16 = t138;
    }
    {
        void * t139 = (void *)((uint8_t *)&F.l16);
        void * t140 = gm_l13;
        gm_tlr9dp305htm7 t141;
        GM_ST(uint8_t, (uint8_t *)&t141 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t141 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t141 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t141 + 16, 0);
        GM_ST(uint8_t, ((uint8_t *)&t141 + 0), ((uint8_t)0ULL));
        GM_ST(void *, ((uint8_t *)&t141 + 8), t140);
        gm_b0_1 t142 = gm_f_push_eb7kbhp_2((void *)NULL, cx, NULL, t139, &t141);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t143 = gm_l0;
        void * t144 = GM_LD(void *, (((uint8_t *)t143) + 384));
        void * t145 = (void *)(((uint8_t *)t144) + 8);
        gm_t88rcucg1b7uk t146 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t145);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t147 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
        void * t148 = gm_l0;
        void * t149 = GM_LD(void *, (((uint8_t *)t148) + 384));
        gm_b16_8 t150 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
        gm_tl874t2atnlh3 t151 = F.l6;
        void * t152 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t149, t150, t151);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t153 = gm_l0;
        void * t154 = GM_LD(void *, (((uint8_t *)t153) + 384));
        gm_b16_8 t155 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
        gm_tl874t2atnlh3 t156 = F.l6;
        void * t157 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t154, t155, t156);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trl2khmuphncd t158;
        GM_ST(gm_b16_8, ((uint8_t *)&t158 + 0), t147);
        GM_ST(void *, ((uint8_t *)&t158 + 16), t152);
        GM_ST(void *, ((uint8_t *)&t158 + 24), t157);
        gm_tl874t2atnlh3 t159 = F.l6;
        gm_tmun1frmr8p8u t160;
        GM_ST(uint8_t, (uint8_t *)&t160 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t160 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t160 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t160 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t160 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t160 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t160 + 0), ((uint8_t)46ULL));
        GM_ST(gm_trl2khmuphncd, ((uint8_t *)&t160 + 8), t158);
        void * t161 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t146, &t160, t159);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l17 = t161;
    }
    {
        gm_trqfvmjtt4sij t162;
        gm_f_list_v5d1o9b_2((void *)&t162, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l18 = t162;
    }
    {
        void * t163 = (void *)((uint8_t *)&F.l18);
        gm_closure t164 = gm_l10;
        uint32_t t165 = gm_l12;
        gm_t88rcucg1b7uk t166 = gm_l7;
        gm_closure t167 = t164;
        gm_node *ccx168 = t167.cx;
        gm_node cn169; { gm_node *f = gm_find(cx, 587034433); if (f) { cn169 = *f; cn169.next = ccx168; ccx168 = &cn169; } }
        void * t170 = t167.code;
        void * t171;
        if (GM_PTR_TAGGED(t170)) {
            t171 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t170))(t165, GM_CONV(gm_csguankko4lmhd, t166));
        } else {
            t171 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t170)(t167.env, ccx168, NULL, t165, t166);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tlr9dp305htm7 t172;
        GM_ST(uint8_t, (uint8_t *)&t172 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t172 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t172 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t172 + 16, 0);
        GM_ST(uint8_t, ((uint8_t *)&t172 + 0), ((uint8_t)0ULL));
        GM_ST(void *, ((uint8_t *)&t172 + 8), t171);
        gm_b0_1 t173 = gm_f_push_eb7kbhp_2((void *)NULL, cx, NULL, t163, &t172);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t174 = gm_l0;
    void * t175 = gm_l1;
    gm_t88rcucg1b7uk t176 = gm_l4;
    gm_closure t177 = gm_l10;
    uint32_t t178 = gm_l9;
    gm_t88rcucg1b7uk t179 = gm_l4;
    gm_closure t180 = t177;
    gm_node *ccx181 = t180.cx;
    gm_node cn182; { gm_node *f = gm_find(cx, 587034433); if (f) { cn182 = *f; cn182.next = ccx181; ccx181 = &cn182; } }
    void * t183 = t180.code;
    void * t184;
    if (GM_PTR_TAGGED(t183)) {
        t184 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t183))(t178, GM_CONV(gm_csguankko4lmhd, t179));
    } else {
        t184 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t183)(t180.env, ccx181, NULL, t178, t179);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
    void * t186 = gm_l17;
    void * t187 = gm_f_loop_with_pattern_d8vl0mj((void *)NULL, cx, NULL, t174, t175, t176, t184, t185, t186);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l19 = t187;
    {
        void * t188 = (void *)((uint8_t *)&F.l11);
        void * t189 = gm_l19;
        gm_trcmmd12cefb1 t190;
        GM_ST(uint8_t, (uint8_t *)&t190 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t190 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t190 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t190 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t190 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t190 + 0), ((uint8_t)4ULL));
        GM_ST(void *, ((uint8_t *)&t190 + 8), t189);
        gm_b0_1 t191 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t188, &t190);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t192 = gm_l0;
    void * t193 = GM_LD(void *, (((uint8_t *)t192) + 384));
    gm_b16_8 t194 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
    gm_tl874t2atnlh3 t195 = F.l6;
    void * t196 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t193, t194, t195);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t196;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_range_test_tqcppmu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, void * a3, void * a4, gm_t88rcucg1b7uk a5, uint8_t a6, uint8_t a7, gm_tl874t2atnlh3 a8) {
    struct gm_fr_range_test_tqcppmu F;
    void * gm_l0; /* cx */
    void * gm_l1; /* elem */
    gm_b16_8 gm_l2; /* lets */
    void * gm_l3; /* lo */
    void * gm_l4; /* hi */
    uint8_t gm_l6; /* inclusive */
    uint8_t gm_l7; /* negated */
    gm_t88rcucg1b7uk gm_l9; /* b */
    gm_closure gm_l11; /* x */
    gm_ts6oqppjh0ba3 gm_l12; /* upper */
    void * gm_l13; /* test */
    GM_STACK_CHECK(&F, 967u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    F.l5 = a5;
    gm_l6 = a6;
    gm_l7 = a7;
    F.l8 = a8;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t5;
    void * t6 = gm_l0;
    gm_t88rcucg1b7uk t7 = F.l5;
    gm_tl874t2atnlh3 t8 = F.l8;
    uint32_t t9 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t6, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l10 = t9;
    gm_closure t10 = ((gm_closure){(void *)gm_f_x_3s1slev, (void *)&F.h, cx});
    gm_l11 = t10;
    uint8_t t11 = gm_l6;
    if (t11) {
        gm_ts6oqppjh0ba3 t12;
        GM_ST(uint8_t, (uint8_t *)&t12 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)11ULL));
        gm_l12 = t12;
    } else {
        gm_ts6oqppjh0ba3 t13;
        GM_ST(uint8_t, (uint8_t *)&t13 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)10ULL));
        gm_l12 = t13;
    }
    {
        gm_t88rcucg1b7uk t14 = gm_l9;
        gm_t88rcucg1b7uk t15 = gm_l9;
        void * t16 = gm_l3;
        gm_closure t17 = gm_l11;
        gm_ts6oqppjh0ba3 t18;
        GM_ST(uint8_t, (uint8_t *)&t18 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)11ULL));
        gm_closure t19 = t17;
        gm_node *ccx20 = t19.cx;
        gm_node cn21; { gm_node *f = gm_find(cx, 587034433); if (f) { cn21 = *f; cn21.next = ccx20; ccx20 = &cn21; } }
        void * t22 = t19.code;
        void * t23;
        if (GM_PTR_TAGGED(t22)) {
            t23 = ((void * (*)(void))GM_PTR_UNTAG(t22))();
        } else {
            t23 = ((void * (*)(void *, gm_node *, gm_node *))t22)(t19.env, ccx20, NULL);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trl9d7m1k5lbd t24;
        GM_ST(uint16_t, (uint8_t *)&t24 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t24 + 4, 0);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t24 + 0), t18);
        GM_ST(void *, ((uint8_t *)&t24 + 8), t16);
        GM_ST(void *, ((uint8_t *)&t24 + 16), t23);
        gm_tl874t2atnlh3 t25 = F.l8;
        gm_tmun1frmr8p8u t26;
        memset(&t26, 0, sizeof t26);
        GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)29ULL));
        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t26 + 8), t24);
        void * t27 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t15, &t26, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t28 = gm_l9;
        gm_ts6oqppjh0ba3 t29 = gm_l12;
        gm_closure t30 = gm_l11;
        gm_closure t31 = t30;
        gm_node *ccx32 = t31.cx;
        gm_node cn33; { gm_node *f = gm_find(cx, 587034433); if (f) { cn33 = *f; cn33.next = ccx32; ccx32 = &cn33; } }
        void * t34 = t31.code;
        void * t35;
        if (GM_PTR_TAGGED(t34)) {
            t35 = ((void * (*)(void))GM_PTR_UNTAG(t34))();
        } else {
            t35 = ((void * (*)(void *, gm_node *, gm_node *))t34)(t31.env, ccx32, NULL);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t36 = gm_l4;
        gm_trl9d7m1k5lbd t37;
        GM_ST(uint16_t, (uint8_t *)&t37 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t37 + 4, 0);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t37 + 0), t29);
        GM_ST(void *, ((uint8_t *)&t37 + 8), t35);
        GM_ST(void *, ((uint8_t *)&t37 + 16), t36);
        gm_tl874t2atnlh3 t38 = F.l8;
        gm_tmun1frmr8p8u t39;
        memset(&t39, 0, sizeof t39);
        GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)29ULL));
        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t39 + 8), t37);
        void * t40 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t28, &t39, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ta612fil812pm t41;
        GM_ST(uint8_t, (uint8_t *)&t41 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t41 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t41 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)1));
        GM_ST(void *, ((uint8_t *)&t41 + 8), t27);
        GM_ST(void *, ((uint8_t *)&t41 + 16), t40);
        gm_tl874t2atnlh3 t42 = F.l8;
        gm_tmun1frmr8p8u t43;
        memset(&t43, 0, sizeof t43);
        GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)30ULL));
        GM_ST(gm_ta612fil812pm, ((uint8_t *)&t43 + 8), t41);
        void * t44 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t14, &t43, t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t44;
    }
    uint8_t t45 = gm_l7;
    if (t45) {
        gm_t88rcucg1b7uk t46 = gm_l9;
        void * t47 = gm_l13;
        gm_t9qkh0rsooc8d t48;
        GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)2ULL));
        gm_t8ghgl2jj0qha t49;
        GM_ST(uint8_t, (uint8_t *)&t49 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t49 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t49 + 4, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t49 + 0), t48);
        GM_ST(void *, ((uint8_t *)&t49 + 8), t47);
        gm_tl874t2atnlh3 t50 = F.l8;
        gm_tmun1frmr8p8u t51;
        memset(&t51, 0, sizeof t51);
        GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)28ULL));
        GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t51 + 8), t49);
        void * t52 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t46, &t51, t50);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t52;
    }
    {
        gm_trqfvmjtt4sij t53;
        gm_f_list_ir0h3tc_2((void *)&t53, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t53;
    }
    {
        void * t54 = (void *)((uint8_t *)&F.l14);
        uint32_t t55 = F.l10;
        void * t56 = gm_l1;
        gm_ttggq7ng4kp3p t57;
        GM_ST(uint32_t, (uint8_t *)&t57 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t57 + 0), t55);
        GM_ST(void *, ((uint8_t *)&t57 + 8), t56);
        gm_trcmmd12cefb1 t58;
        GM_ST(uint8_t, (uint8_t *)&t58 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t58 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t58 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t58 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t58 + 8), t57);
        gm_b0_1 t59 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t54, &t58);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t60 = (void *)((uint8_t *)&F.l14);
    gm_b16_8 t61 = gm_l2;
    gm_b0_1 t62 = gm_f_extend_nkql463_2((void *)NULL, cx, NULL, t60, t61);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t63 = gm_l9;
    gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
    void * t65 = gm_l13;
    gm_tl874t2atnlh3 t66 = F.l8;
    void * t67 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t63, t64, t65, t66);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t67;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_tuple_elem_join_om8llaj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_tuple_elem_join_om8llaj F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* elems */
    void * gm_l2; /* tys */
    gm_t88rcucg1b7uk gm_l3; /* first */
    uint8_t gm_l4; /* differ */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_t88rcucg1b7uk gm_l7; /* e */
    gm_t88rcucg1b7uk gm_l8; /* r */
    gm_t88rcucg1b7uk gm_l9; /* joined */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_t88rcucg1b7uk gm_l12; /* e */
    gm_t88rcucg1b7uk gm_l13; /* r */
    GM_STACK_CHECK(&F, 714u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l14;
    uint8_t gm_l15;
    gm_th2lqbo77pvsc gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    gm_t53at80pfdus3 gm_l19;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_l2 = t22;
    void * t23 = gm_l0;
    void * t24 = (void *)(((uint8_t *)t23) + 440);
    void * t25 = gm_l0;
    void * t26 = GM_LD(void *, (((uint8_t *)t25) + 384));
    void * t27 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t28)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t28, gm_srclfnv05vuf0b8, 160, 37);
    gm_t88rcucg1b7uk t29 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t27) + (uintptr_t)((uint64_t)0ULL) * 4));
    gm_t88rcucg1b7uk t30 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t24, t26, t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t30;
    gm_l4 = ((uint8_t)0);
    gm_b16_8 t31 = gm_l1;
    gm_l5 = t31;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t32 = gm_l6;
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t34 = (t32 < t33);
            if (!t34) {
                goto gm_lb1;
            }
            {
                void * t35 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t37 = gm_l6;
                {
                    {
                        gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t35) + (uintptr_t)t37 * 4));
                        gm_l7 = t38;
                        void * t39 = gm_l0;
                        void * t40 = (void *)(((uint8_t *)t39) + 440);
                        void * t41 = gm_l0;
                        void * t42 = GM_LD(void *, (((uint8_t *)t41) + 384));
                        gm_t88rcucg1b7uk t43 = gm_l7;
                        gm_t88rcucg1b7uk t44 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t40, t42, t43);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l8 = t44;
                        void * t45 = gm_l2;
                        gm_t88rcucg1b7uk t46 = gm_l8;
                        uint8_t t47 = gm_f_has_infer_3o82a0b(t45, GM_CONV(gm_csguankko4lmhd, t46));
                        if (t47) {
                            gm_l14 = ((uint8_t)1);
                        } else {
                            void * t48 = gm_l2;
                            gm_t88rcucg1b7uk t49 = gm_l8;
                            uint8_t t50 = gm_f_is_error_8k27gd1(t48, GM_CONV(gm_csguankko4lmhd, t49));
                            gm_l14 = t50;
                        }
                        uint8_t t51 = gm_l14;
                        if (t51) {
                            gm_tkn42u7na3t81 t52;
                            memset(&t52, 0, sizeof t52);
                            F.ret = t52;
                            goto gm_fret;
                        }
                        gm_t88rcucg1b7uk t53 = gm_l8;
                        gm_t88rcucg1b7uk t54 = gm_l3;
                        uint8_t t55 = (!gm_eq9m6mvtmgde(((uint8_t *)&t53), ((uint8_t *)&t54)));
                        if (t55) {
                            gm_l4 = ((uint8_t)1);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 162, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t56 = gm_l6;
            uint64_t r57; bool o58 = __builtin_add_overflow(t56, ((uint64_t)1ULL), &r57);
            uint64_t t59 = r57;
            gm_l6 = t59;
        }
    }
gm_lb1:;
    uint8_t t60 = gm_l4;
    uint8_t t61 = (uint8_t)!t60;
    if (t61) {
        gm_tkn42u7na3t81 t62;
        memset(&t62, 0, sizeof t62);
        F.ret = t62;
        goto gm_fret;
    }
    void * t63 = gm_l0;
    void * t64 = (void *)(((uint8_t *)t63) + 440);
    void * t65 = gm_l0;
    void * t66 = GM_LD(void *, (((uint8_t *)t65) + 384));
    void * t67 = gm_l0;
    gm_b16_8 t68 = gm_l1;
    gm_t88rcucg1b7uk t69 = gm_f_join_type_cck70vp((void *)NULL, cx, NULL, t67, t68);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t70 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t64, t66, t69);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t70;
    gm_b16_8 t71 = gm_l1;
    gm_l10 = t71;
    gm_l11 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t72 = gm_l11;
            uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            uint8_t t74 = (t72 < t73);
            if (!t74) {
                goto gm_lb6;
            }
            {
                void * t75 = GM_LD(void *, ((uint8_t *)&gm_l10));
                uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint64_t t77 = gm_l11;
                {
                    {
                        gm_t88rcucg1b7uk t78 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t75) + (uintptr_t)t77 * 4));
                        gm_l12 = t78;
                        void * t79 = gm_l0;
                        void * t80 = (void *)(((uint8_t *)t79) + 440);
                        void * t81 = gm_l0;
                        void * t82 = GM_LD(void *, (((uint8_t *)t81) + 384));
                        gm_t88rcucg1b7uk t83 = gm_l12;
                        gm_t88rcucg1b7uk t84 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t80, t82, t83);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l13 = t84;
                        {
                            {
                                gm_t88rcucg1b7uk t85 = gm_l13;
                                gm_t88rcucg1b7uk t86 = gm_l9;
                                uint8_t t87 = (!gm_eq9m6mvtmgde(((uint8_t *)&t85), ((uint8_t *)&t86)));
                                if (!t87) {
                                    goto gm_lb12;
                                }
                                void * t88 = gm_l0;
                                gm_t88rcucg1b7uk t89 = gm_l13;
                                gm_t88rcucg1b7uk t90 = gm_l9;
                                gm_f_coercion_steps_ibqvhta((void *)&gm_l16, (void *)NULL, cx, NULL, t88, t89, t90);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        uint8_t t91 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
                                        if (t91) {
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
                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 171, 32);
                                }
gm_lb13:;
                                uint8_t t92 = gm_l15;
                                if (!t92) {
                                    goto gm_lb12;
                                }
                                void * t93 = gm_l2;
                                gm_t88rcucg1b7uk t94 = gm_l13;
                                uint8_t t95 = gm_f_is_positional_array_6sufsk8(t93, GM_CONV(gm_csguankko4lmhd, t94));
                                if (t95) {
                                    void * t96 = gm_l2;
                                    gm_t88rcucg1b7uk t97 = gm_l9;
                                    gm_f_kind_jcnt4hm((void *)&gm_l19, t96, GM_CONV(gm_csguankko4lmhd, t97));
                                    {
                                        {
                                            uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                                            uint8_t t99 = (uint8_t)(t98 == ((uint8_t)10ULL));
                                            if (!t99) {
                                                goto gm_lb17;
                                            }
                                            gm_l18 = ((uint8_t)1);
                                            goto gm_lb16;
                                        }
gm_lb17:;
                                        {
                                            gm_l18 = ((uint8_t)0);
                                            goto gm_lb16;
                                        }
gm_lb18:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 171, 109);
                                    }
gm_lb16:;
                                    uint8_t t100 = gm_l18;
                                    gm_l17 = t100;
                                } else {
                                    gm_l17 = ((uint8_t)0);
                                }
                                uint8_t t101 = gm_l17;
                                uint8_t t102 = (uint8_t)!t101;
                                if (!t102) {
                                    goto gm_lb12;
                                }
                                gm_tkn42u7na3t81 t103;
                                memset(&t103, 0, sizeof t103);
                                F.ret = t103;
                                goto gm_fret;
                            }
gm_lb12:;
                        }
gm_lb11:;
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 169, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t104 = gm_l11;
            uint64_t r105; bool o106 = __builtin_add_overflow(t104, ((uint64_t)1ULL), &r105);
            uint64_t t107 = r105;
            gm_l11 = t107;
        }
    }
gm_lb6:;
    gm_t88rcucg1b7uk t108 = gm_l9;
    gm_tkn42u7na3t81 t109;
    GM_ST(uint8_t, (uint8_t *)&t109 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t109 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t109), t108);
    ((uint8_t *)&t109)[4] = 1;
    F.ret = t109;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void * gm_f_x_3s1slev(void *env, gm_node *cx, gm_node *inst);
