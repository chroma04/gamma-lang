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
/* Whether the program is built with AddressSanitizer (gcc defines the first, Clang has the
   feature test). */
#if defined(__SANITIZE_ADDRESS__)
#define GM_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define GM_ASAN 1
#endif
#endif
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
#ifdef GM_ASAN
    /* For AddressSanitizer: the fiber's stack, and the stack of the code that ran it last,
       to which it switches back. */
    const void *stack_lo, *from_lo;
    size_t stack_len, from_len;
#endif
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
GM_NOINLINE int gm_c_vm_run_j1mlbuk_2269(struct gm_fr_vm_run_j1mlbuk *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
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
extern const uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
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
            int64_t t19 = (int64_t)((uint64_t)t17 + (uint64_t)t18);
            gm_l9 = t19;
        } else {
            uint8_t t20 = gm_l0;
            uint8_t t21 = ((t20 == ((uint8_t)1ULL)));
            if (t21) {
                int64_t t22 = gm_l7;
                int64_t t23 = gm_l8;
                int64_t t24 = (int64_t)((uint64_t)t22 - (uint64_t)t23);
                gm_l11 = t24;
            } else {
                int64_t t25 = gm_l7;
                int64_t t26 = gm_l8;
                int64_t t27 = (int64_t)((uint64_t)t25 * (uint64_t)t26);
                gm_l11 = t27;
            }
            int64_t t28 = gm_l11;
            gm_l9 = t28;
        }
        {
            {
                uint8_t t29 = gm_l2;
                uint8_t t30 = (uint8_t)!t29;
                if (!t30) {
                    goto gm_lb2;
                }
                int64_t t31 = gm_l9;
                uint64_t t32;
                memset(&t32, 0, sizeof t32); memcpy(&t32, ((uint8_t *)&t31), sizeof t32 < 8 ? sizeof t32 : 8);
                uint32_t t33 = gm_l3;
                int64_t t34 = gm_f_sext_g6f00aa(t32, t33);
                int64_t t35 = gm_l9;
                uint8_t t36 = (!(t34 == t35));
                if (!t36) {
                    goto gm_lb2;
                }
                gm_tf5srh4mp4b3i t37;
                memset(&t37, 0, sizeof t37);
                F.ret = t37;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        int64_t t38 = gm_l9;
        uint64_t t39;
        memset(&t39, 0, sizeof t39); memcpy(&t39, ((uint8_t *)&t38), sizeof t39 < 8 ? sizeof t39 : 8);
        uint64_t t40 = gm_l6;
        uint64_t t41 = (uint64_t)(t39 & t40);
        gm_tf5srh4mp4b3i t42;
        GM_ST(uint8_t, (uint8_t *)&t42 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t42 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t42 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t42), t41);
        ((uint8_t *)&t42)[8] = 1;
        F.ret = t42;
        goto gm_fret;
    }
    uint8_t t43 = gm_l0;
    uint8_t t44 = ((t43 == ((uint8_t)0ULL)));
    if (t44) {
        uint64_t t45 = gm_l4;
        uint64_t t46 = gm_l5;
        uint64_t t47 = (uint64_t)((uint64_t)t45 + (uint64_t)t46);
        gm_l10 = t47;
    } else {
        uint8_t t48 = gm_l0;
        uint8_t t49 = ((t48 == ((uint8_t)1ULL)));
        if (t49) {
            uint64_t t50 = gm_l4;
            uint64_t t51 = gm_l5;
            uint64_t t52 = (uint64_t)((uint64_t)t50 - (uint64_t)t51);
            gm_l12 = t52;
        } else {
            uint64_t t53 = gm_l4;
            uint64_t t54 = gm_l5;
            uint64_t t55 = (uint64_t)((uint64_t)t53 * (uint64_t)t54);
            gm_l12 = t55;
        }
        uint64_t t56 = gm_l12;
        gm_l10 = t56;
    }
    {
        {
            uint8_t t57 = gm_l2;
            uint8_t t58 = (uint8_t)!t57;
            if (!t58) {
                goto gm_lb4;
            }
            uint8_t t59 = gm_l0;
            uint8_t t60 = ((t59 == ((uint8_t)1ULL)));
            if (t60) {
                uint64_t t61 = gm_l4;
                uint64_t t62 = gm_l5;
                uint8_t t63 = (t61 < t62);
                gm_l13 = t63;
            } else {
                uint64_t t64 = gm_l10;
                uint64_t t65 = gm_l6;
                uint8_t t66 = (t64 > t65);
                gm_l13 = t66;
            }
            uint8_t t67 = gm_l13;
            if (!t67) {
                goto gm_lb4;
            }
            gm_tf5srh4mp4b3i t68;
            memset(&t68, 0, sizeof t68);
            F.ret = t68;
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    uint64_t t69 = gm_l10;
    uint64_t t70 = gm_l6;
    uint64_t t71 = (uint64_t)(t69 & t70);
    gm_tf5srh4mp4b3i t72;
    GM_ST(uint8_t, (uint8_t *)&t72 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t72 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t72 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t72), t71);
    ((uint8_t *)&t72)[8] = 1;
    F.ret = t72;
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
            uint64_t t17 = (uint64_t)((uint64_t)t16 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t17;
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
        uint32_t t6 = (uint32_t)((uint32_t)t5 - (uint32_t)((uint32_t)1ULL));
        uint64_t t7 = (uint64_t)t6;
        unsigned __int128 n8 = (unsigned __int128)t7;
        if (n8 >= 64) gm_trap_shift((uint64_t)n8, "u64", gm_srch12rfrebvus5, 20, 75);
        uint64_t t9 = (uint64_t)((uint64_t)t4 << (int)n8);
        int64_t t10;
        memset(&t10, 0, sizeof t10); memcpy(&t10, ((uint8_t *)&t9), sizeof t10 < 8 ? sizeof t10 : 8);
        gm_l1 = t10;
    }
    int64_t t11 = gm_l1;
    F.ret = t11;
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
        uint64_t t8 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n7);
        uint64_t t9 = (uint64_t)((uint64_t)t8 - (uint64_t)((uint64_t)1ULL));
        gm_l1 = t9;
    }
    uint64_t t10 = gm_l1;
    F.ret = t10;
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
    uint64_t t5 = (uint64_t)((uint64_t)t2 - (uint64_t)t4);
    unsigned __int128 n6 = (unsigned __int128)((uint64_t)12ULL);
    if (n6 >= 64) gm_trap_shift((uint64_t)n6, "u64", gm_srcq7ohh8h77bn7, 209, 10);
    uint64_t t7 = (uint64_t)(t5 >> (int)n6);
    gm_l4 = t7;
    uint64_t t8 = gm_l4;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 8));
    uint64_t t11 = (uint64_t)t10;
    uint8_t t12 = (t8 >= t11);
    if (t12) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, ((uint8_t *)t13));
    uint64_t t15 = gm_l4;
    uint64_t t16 = gm_f_us_cuv01fp(t15);
    void * t17 = (void *)(((uint8_t *)t14) + (uintptr_t)t16 * 32);
    gm_l5 = t17;
    void * t18 = gm_l5;
    uint8_t t19 = (uint8_t)(GM_LD(void *, ((uint8_t *)t18)) != 0);
    if (t19) {
        void * t20 = GM_LD(void *, ((uint8_t *)t18));
        gm_l6 = t20;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    uint64_t t21 = gm_l1;
    void * t22 = gm_l5;
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 8));
    uint64_t r24; bool o25 = __builtin_sub_overflow(t21, t23, &r24);
    if (o25) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 213, 12);
    uint64_t t26 = r24;
    gm_l7 = t26;
    uint64_t t27 = gm_l7;
    void * t28 = gm_l5;
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t28) + 16));
    unsigned __int128 n30 = (unsigned __int128)t29;
    if (n30 >= 64) gm_trap_shift((uint64_t)n30, "u64", gm_srcq7ohh8h77bn7, 214, 10);
    uint64_t t31 = (uint64_t)(t27 >> (int)n30);
    gm_l8 = t31;
    void * t32 = gm_l6;
    uint64_t t33 = gm_l8;
    uint64_t t34 = gm_f_us_cuv01fp(t33);
    void * t35 = (void *)(((uint8_t *)t32) + (uintptr_t)t34 * 24);
    gm_l9 = t35;
    uint64_t t36 = gm_l7;
    uint64_t t37 = gm_l8;
    void * t38 = gm_l5;
    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)t38) + 16));
    unsigned __int128 n40 = (unsigned __int128)t39;
    if (n40 >= 64) gm_trap_shift((uint64_t)n40, "u64", gm_srcq7ohh8h77bn7, 216, 19);
    uint64_t r41 = (uint64_t)((uint64_t)t37 << (int)n40);
    bool o42 = (uint64_t)(r41 >> (int)n40) != t37;
    if (o42) gm_trap("integer overflow in `<<`", gm_srcq7ohh8h77bn7, 216, 19);
    uint64_t t43 = r41;
    uint64_t r44; bool o45 = __builtin_sub_overflow(t36, t43, &r44);
    if (o45) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 216, 12);
    uint64_t t46 = r44;
    gm_l10 = t46;
    void * t47 = gm_l9;
    uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)t47) + 17));
    uint8_t t49 = (uint8_t)!t48;
    if (t49) {
        gm_l13 = ((uint8_t)1);
    } else {
        uint64_t t50 = gm_l2;
        void * t51 = gm_l9;
        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)t51) + 8));
        uint8_t t53 = (t50 > t52);
        gm_l13 = t53;
    }
    uint8_t t54 = gm_l13;
    if (t54) {
        gm_l12 = ((uint8_t)1);
    } else {
        uint64_t t55 = gm_l10;
        void * t56 = gm_l9;
        uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t56) + 8));
        uint64_t t58 = gm_l2;
        uint64_t r59; bool o60 = __builtin_sub_overflow(t57, t58, &r59);
        if (o60) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 217, 44);
        uint64_t t61 = r59;
        uint8_t t62 = (t55 > t61);
        gm_l12 = t62;
    }
    uint8_t t63 = gm_l12;
    if (t63) {
        gm_l11 = ((uint8_t)1);
    } else {
        uint8_t t64 = gm_l3;
        if (t64) {
            void * t65 = gm_l9;
            uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)t65) + 18));
            uint8_t t67 = (uint8_t)!t66;
            gm_l14 = t67;
        } else {
            gm_l14 = ((uint8_t)0);
        }
        uint8_t t68 = gm_l14;
        gm_l11 = t68;
    }
    uint8_t t69 = gm_l11;
    if (t69) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t70 = gm_l9;
    void * t71 = GM_LD(void *, ((uint8_t *)t70));
    uint64_t t72 = gm_l10;
    uint64_t t73 = gm_f_us_cuv01fp(t72);
    void * t74 = (void *)(((uint8_t *)t71) + (uintptr_t)t73 * 1);
    void * t75 = t74;
    F.ret = t75;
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
    uint32_t t11 = (uint32_t)((uint32_t)t10 - (uint32_t)((uint32_t)1ULL));
    GM_ST(uint32_t, (((uint8_t *)t8) + 672), t11);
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
GM_NOINLINE int gm_c_vm_run_j1mlbuk_2269(struct gm_fr_vm_run_j1mlbuk *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    uint8_t t2270 = F.l11;
    if (t2270) {
        return 1;
    }
    void * t2271 = F.l7;
    void * t2272 = F.l9;
    uint64_t t2273 = gm_f_bc_pc_vubo137(t2271, t2272);
    F.l8 = t2273;
    F.l55 = ((uint64_t)0ULL);
    void * t2274 = F.l7;
    uint64_t t2275 = F.l8;
    gm_t9qkh0rsooc8d t2276 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t2274) + (uintptr_t)t2275 * 16));
    uint8_t t2277 = GM_LD(uint8_t, (((uint8_t *)&t2276) + 0));
    uint8_t t2278 = (uint8_t)((t2277 == ((uint8_t)1ULL)));
    gm_t9qkh0rsooc8d t2279;
    GM_ST(uint8_t, ((uint8_t *)&t2279 + 0), ((uint8_t)1ULL));
    if (t2278) {
        void * t2280 = F.l5;
        uint8_t t2281 = (uint8_t)(GM_LD(void *, (((uint8_t *)t2280) + 40)) != 0);
        if (t2281) {
            void * t2282 = GM_LD(void *, (((uint8_t *)t2280) + 40));
            F.l56 = t2282;
        } else {
            void * t2283 = F.l0;
            gm_tl874t2atnlh3 t2284 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
            gm_b16_8 t2285;
            GM_ST(void *, (uint8_t *)&t2285, (void *)(gm_s588gr73ph5f5));
            GM_ST(uintptr_t, (uint8_t *)&t2285 + 8, (uintptr_t)(44));
            gm_t76123gfet73g t2286;
            gm_f_trap_qh84l9d((void *)&t2286, (void *)NULL, cx, NULL, t2283, t2284, t2285);
            if (gm_unw.kind) {
                return 2;
            }
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2286);
            return 3;
        }
        void * t2287 = F.l56;
        void * t2288 = F.l5;
        uint32_t t2289 = GM_LD(uint32_t, (((uint8_t *)t2288) + 48));
        gm_tbl8il92l97ut t2290;
        GM_ST(uint32_t, (uint8_t *)&t2290 + 12, 0);
        GM_ST(void *, ((uint8_t *)&t2290 + 0), t2287);
        GM_ST(uint32_t, ((uint8_t *)&t2290 + 8), t2289);
        F.l57 = t2290;
        void * t2291 = F.l0;
        void * t2292 = (void *)((uint8_t *)&F.l57);
        void * t2293 = F.l5;
        void * t2294 = GM_LD(void *, (((uint8_t *)t2293) + 8));
        void * t2295 = F.l6;
        uint64_t t2296 = F.l8;
        gm_f_vm_framed_2rvc146((void *)&F.l58, (void *)NULL, cx, NULL, t2291, t2292, t2294, t2295, t2296);
        if (gm_unw.kind) {
            return 2;
        }
        void * t2297 = F.l5;
        uint32_t t2298 = GM_LD(uint32_t, (((uint8_t *)&F.l57) + 8));
        GM_ST(uint32_t, (((uint8_t *)t2297) + 48), t2298);
        uint8_t t2299 = (uint8_t)!((((uint8_t *)&F.l58))[0] != 0);
        if (t2299) {
            uint64_t t2300 = GM_LD(uint64_t, (((uint8_t *)&F.l58) + 8));
            F.l124 = t2300;
        } else {
            {
                memmove(((uint8_t *)&F.l59), (((uint8_t *)&F.l58) + 8), 24);
            }
            {
                void * t2301 = F.l0;
                void * t2302 = F.l5;
                gm_t76123gfet73g t2303 = GM_LD(gm_t76123gfet73g, ((uint8_t *)&F.l59));
                gm_f_vm_raise_ukgt13n((void *)&F.l125, (void *)NULL, cx, NULL, t2301, t2302, &t2303);
                if (gm_unw.kind) {
                    return 2;
                }
            }
            uint8_t t2304 = (uint8_t)!((((uint8_t *)&F.l125))[0] != 0);
            if (t2304) {
            } else {
                gm_t76123gfet73g t2305 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&F.l125) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2305);
                return 3;
            }
            void * t2306 = GM_LD(void *, (((uint8_t *)&F.l125) + 8));
            F.l5 = t2306;
            void * t2307 = F.l5;
            uint64_t t2308 = GM_LD(uint64_t, (((uint8_t *)t2307) + 56));
            F.l124 = t2308;
        }
        uint64_t t2309 = F.l124;
        F.l55 = t2309;
    } else {
        void * t2310 = F.l0;
        void * t2311 = F.l5;
        uint32_t t2312 = GM_LD(uint32_t, (((uint8_t *)t2311) + 48));
        void * t2313 = F.l5;
        void * t2314 = GM_LD(void *, (((uint8_t *)t2313) + 8));
        void * t2315 = F.l6;
        uint64_t t2316 = F.l8;
        void * t2317 = F.l5;
        gm_b16_8 t2318 = GM_LD(gm_b16_8, (((uint8_t *)t2317) + 24));
        gm_f_vm_free_3sul3fv((void *)&F.l127, (void *)NULL, cx, NULL, t2310, t2312, t2314, t2315, t2316, t2318);
        if (gm_unw.kind) {
            return 2;
        }
        uint8_t t2319 = (uint8_t)!((((uint8_t *)&F.l127))[0] != 0);
        if (t2319) {
            uint64_t t2320 = GM_LD(uint64_t, (((uint8_t *)&F.l127) + 8));
            F.l126 = t2320;
        } else {
            {
                memmove(((uint8_t *)&F.l60), (((uint8_t *)&F.l127) + 8), 24);
            }
            {
                void * t2321 = F.l0;
                void * t2322 = F.l5;
                gm_t76123gfet73g t2323 = GM_LD(gm_t76123gfet73g, ((uint8_t *)&F.l60));
                gm_f_vm_raise_ukgt13n((void *)&F.l128, (void *)NULL, cx, NULL, t2321, t2322, &t2323);
                if (gm_unw.kind) {
                    return 2;
                }
            }
            uint8_t t2324 = (uint8_t)!((((uint8_t *)&F.l128))[0] != 0);
            if (t2324) {
            } else {
                gm_t76123gfet73g t2325 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&F.l128) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2325);
                return 3;
            }
            void * t2326 = GM_LD(void *, (((uint8_t *)&F.l128) + 8));
            F.l5 = t2326;
            void * t2327 = F.l5;
            uint64_t t2328 = GM_LD(uint64_t, (((uint8_t *)t2327) + 56));
            F.l126 = t2328;
        }
        uint64_t t2329 = F.l126;
        F.l55 = t2329;
    }
    uint64_t t2330 = F.l55;
    uint8_t t2331 = ((t2330 == ((uint64_t)18446744073709551615ULL)));
    if (t2331) {
        void * t2332 = F.l5;
        {
            {
                uint8_t t2333 = (uint8_t)(GM_LD(void *, ((uint8_t *)t2332)) != 0);
                if (t2333) {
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
        uint8_t t2334 = F.l129;
        if (t2334) {
            return 1;
        }
        void * t2335 = F.l0;
        void * t2336 = F.l5;
        gm_f_vm_ret_ng182f0((void *)&F.l130, (void *)NULL, cx, NULL, t2335, t2336, ((uint8_t)0), ((uint64_t)0ULL));
        if (gm_unw.kind) {
            return 2;
        }
        uint8_t t2337 = (uint8_t)!((((uint8_t *)&F.l130))[0] != 0);
        if (t2337) {
        } else {
            gm_t76123gfet73g t2338 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&F.l130) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2338);
            return 3;
        }
        void * t2339 = GM_LD(void *, (((uint8_t *)&F.l130) + 8));
        F.l5 = t2339;
        void * t2340 = F.l5;
        uint64_t t2341 = GM_LD(uint64_t, (((uint8_t *)t2340) + 56));
        F.l55 = t2341;
    }
    void * t2342 = F.l5;
    void * t2343 = GM_LD(void *, (((uint8_t *)t2342) + 16));
    F.l6 = t2343;
    void * t2344 = F.l5;
    void * t2345 = GM_LD(void *, (((uint8_t *)t2344) + 8));
    void * t2346 = GM_LD(void *, (((uint8_t *)t2345) + 16));
    F.l7 = t2346;
    void * t2347 = F.l7;
    uint64_t t2348 = F.l55;
    void * t2349 = gm_f_bc_at_91tc4br(t2347, t2348);
    F.l9 = t2349;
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
                                                            uint64_t t201 = (uint64_t)((uint64_t)t199 << (int)n200);
                                                            uint64_t t202 = (uint64_t)(t196 | t201);
                                                            GM_ST(uint64_t, (((uint8_t *)t191) + (uintptr_t)t193 * 8), t202);
                                                            goto gm_lb9;
                                                        }
gm_lb11:;
                                                        {
                                                            uint8_t t203 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t204 = (uint8_t)(t203 == ((uint8_t)4ULL));
                                                            if (!t204) {
                                                                goto gm_lb12;
                                                            }
                                                            void * t205 = F.l6;
                                                            void * t206 = F.l12;
                                                            uint32_t t207 = GM_LD(uint32_t, (((uint8_t *)t206) + 8));
                                                            uint64_t t208 = GM_LD(uint64_t, (((uint8_t *)t205) + (uintptr_t)t207 * 8));
                                                            int64_t t209;
                                                            memset(&t209, 0, sizeof t209); memcpy(&t209, ((uint8_t *)&t208), sizeof t209 < 8 ? sizeof t209 : 8);
                                                            void * t210 = F.l6;
                                                            void * t211 = F.l12;
                                                            uint32_t t212 = GM_LD(uint32_t, (((uint8_t *)t211) + 12));
                                                            uint64_t t213 = GM_LD(uint64_t, (((uint8_t *)t210) + (uintptr_t)t212 * 8));
                                                            int64_t t214;
                                                            memset(&t214, 0, sizeof t214); memcpy(&t214, ((uint8_t *)&t213), sizeof t214 < 8 ? sizeof t214 : 8);
                                                            int64_t r215; bool o216 = __builtin_add_overflow(t209, t214, &r215);
                                                            gm_t913bb735pvt5 t217;
                                                            if (o216) {
                                                            gm_t913bb735pvt5 t218;
                                                            memset(&t218, 0, sizeof t218);
                                                                t217 = t218;
                                                            } else {
                                                            int64_t t219 = r215;
                                                            gm_t913bb735pvt5 t220;
                                                            GM_ST(uint8_t, (uint8_t *)&t220 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t220 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t220 + 12, 0);
                                                            GM_ST(int64_t, ((uint8_t *)&t220), t219);
                                                            ((uint8_t *)&t220)[8] = 1;
                                                                t217 = t220;
                                                            }
                                                            F.l62 = t217;
                                                            uint8_t t221 = (uint8_t)((((uint8_t *)&F.l62))[8] != 0);
                                                            if (t221) {
                                                                int64_t t222 = GM_LD(int64_t, ((uint8_t *)&F.l62));
                                                                F.l13 = t222;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t223 = F.l6;
                                                            void * t224 = F.l12;
                                                            uint32_t t225 = GM_LD(uint32_t, (((uint8_t *)t224) + 4));
                                                            int64_t t226 = F.l13;
                                                            uint64_t t227;
                                                            memset(&t227, 0, sizeof t227); memcpy(&t227, ((uint8_t *)&t226), sizeof t227 < 8 ? sizeof t227 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t223) + (uintptr_t)t225 * 8), t227);
                                                            goto gm_lb9;
                                                        }
gm_lb12:;
                                                        {
                                                            uint8_t t228 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t229 = (uint8_t)(t228 == ((uint8_t)5ULL));
                                                            if (!t229) {
                                                                goto gm_lb13;
                                                            }
                                                            void * t230 = F.l6;
                                                            void * t231 = F.l12;
                                                            uint32_t t232 = GM_LD(uint32_t, (((uint8_t *)t231) + 8));
                                                            uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)t230) + (uintptr_t)t232 * 8));
                                                            int64_t t234;
                                                            memset(&t234, 0, sizeof t234); memcpy(&t234, ((uint8_t *)&t233), sizeof t234 < 8 ? sizeof t234 : 8);
                                                            void * t235 = F.l6;
                                                            void * t236 = F.l12;
                                                            uint32_t t237 = GM_LD(uint32_t, (((uint8_t *)t236) + 12));
                                                            uint64_t t238 = GM_LD(uint64_t, (((uint8_t *)t235) + (uintptr_t)t237 * 8));
                                                            int64_t t239;
                                                            memset(&t239, 0, sizeof t239); memcpy(&t239, ((uint8_t *)&t238), sizeof t239 < 8 ? sizeof t239 : 8);
                                                            int64_t r240; bool o241 = __builtin_sub_overflow(t234, t239, &r240);
                                                            gm_t913bb735pvt5 t242;
                                                            if (o241) {
                                                            gm_t913bb735pvt5 t243;
                                                            memset(&t243, 0, sizeof t243);
                                                                t242 = t243;
                                                            } else {
                                                            int64_t t244 = r240;
                                                            gm_t913bb735pvt5 t245;
                                                            GM_ST(uint8_t, (uint8_t *)&t245 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t245 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t245 + 12, 0);
                                                            GM_ST(int64_t, ((uint8_t *)&t245), t244);
                                                            ((uint8_t *)&t245)[8] = 1;
                                                                t242 = t245;
                                                            }
                                                            F.l63 = t242;
                                                            uint8_t t246 = (uint8_t)((((uint8_t *)&F.l63))[8] != 0);
                                                            if (t246) {
                                                                int64_t t247 = GM_LD(int64_t, ((uint8_t *)&F.l63));
                                                                F.l14 = t247;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t248 = F.l6;
                                                            void * t249 = F.l12;
                                                            uint32_t t250 = GM_LD(uint32_t, (((uint8_t *)t249) + 4));
                                                            int64_t t251 = F.l14;
                                                            uint64_t t252;
                                                            memset(&t252, 0, sizeof t252); memcpy(&t252, ((uint8_t *)&t251), sizeof t252 < 8 ? sizeof t252 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t248) + (uintptr_t)t250 * 8), t252);
                                                            goto gm_lb9;
                                                        }
gm_lb13:;
                                                        {
                                                            uint8_t t253 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t254 = (uint8_t)(t253 == ((uint8_t)6ULL));
                                                            if (!t254) {
                                                                goto gm_lb14;
                                                            }
                                                            void * t255 = F.l6;
                                                            void * t256 = F.l12;
                                                            uint32_t t257 = GM_LD(uint32_t, (((uint8_t *)t256) + 8));
                                                            uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)t255) + (uintptr_t)t257 * 8));
                                                            int64_t t259;
                                                            memset(&t259, 0, sizeof t259); memcpy(&t259, ((uint8_t *)&t258), sizeof t259 < 8 ? sizeof t259 : 8);
                                                            void * t260 = F.l6;
                                                            void * t261 = F.l12;
                                                            uint32_t t262 = GM_LD(uint32_t, (((uint8_t *)t261) + 12));
                                                            uint64_t t263 = GM_LD(uint64_t, (((uint8_t *)t260) + (uintptr_t)t262 * 8));
                                                            int64_t t264;
                                                            memset(&t264, 0, sizeof t264); memcpy(&t264, ((uint8_t *)&t263), sizeof t264 < 8 ? sizeof t264 : 8);
                                                            int64_t r265; bool o266 = __builtin_mul_overflow(t259, t264, &r265);
                                                            gm_t913bb735pvt5 t267;
                                                            if (o266) {
                                                            gm_t913bb735pvt5 t268;
                                                            memset(&t268, 0, sizeof t268);
                                                                t267 = t268;
                                                            } else {
                                                            int64_t t269 = r265;
                                                            gm_t913bb735pvt5 t270;
                                                            GM_ST(uint8_t, (uint8_t *)&t270 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t270 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t270 + 12, 0);
                                                            GM_ST(int64_t, ((uint8_t *)&t270), t269);
                                                            ((uint8_t *)&t270)[8] = 1;
                                                                t267 = t270;
                                                            }
                                                            F.l64 = t267;
                                                            uint8_t t271 = (uint8_t)((((uint8_t *)&F.l64))[8] != 0);
                                                            if (t271) {
                                                                int64_t t272 = GM_LD(int64_t, ((uint8_t *)&F.l64));
                                                                F.l15 = t272;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t273 = F.l6;
                                                            void * t274 = F.l12;
                                                            uint32_t t275 = GM_LD(uint32_t, (((uint8_t *)t274) + 4));
                                                            int64_t t276 = F.l15;
                                                            uint64_t t277;
                                                            memset(&t277, 0, sizeof t277); memcpy(&t277, ((uint8_t *)&t276), sizeof t277 < 8 ? sizeof t277 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t273) + (uintptr_t)t275 * 8), t277);
                                                            goto gm_lb9;
                                                        }
gm_lb14:;
                                                        {
                                                            uint8_t t278 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t279 = (uint8_t)(t278 == ((uint8_t)7ULL));
                                                            if (!t279) {
                                                                goto gm_lb15;
                                                            }
                                                            void * t280 = F.l6;
                                                            void * t281 = F.l12;
                                                            uint32_t t282 = GM_LD(uint32_t, (((uint8_t *)t281) + 4));
                                                            void * t283 = F.l6;
                                                            void * t284 = F.l12;
                                                            uint32_t t285 = GM_LD(uint32_t, (((uint8_t *)t284) + 8));
                                                            uint64_t t286 = GM_LD(uint64_t, (((uint8_t *)t283) + (uintptr_t)t285 * 8));
                                                            void * t287 = F.l6;
                                                            void * t288 = F.l12;
                                                            uint32_t t289 = GM_LD(uint32_t, (((uint8_t *)t288) + 12));
                                                            uint64_t t290 = GM_LD(uint64_t, (((uint8_t *)t287) + (uintptr_t)t289 * 8));
                                                            uint64_t r291; bool o292 = __builtin_add_overflow(t286, t290, &r291);
                                                            gm_tf5srh4mp4b3i t293;
                                                            if (o292) {
                                                            gm_tf5srh4mp4b3i t294;
                                                            memset(&t294, 0, sizeof t294);
                                                                t293 = t294;
                                                            } else {
                                                            uint64_t t295 = r291;
                                                            gm_tf5srh4mp4b3i t296;
                                                            GM_ST(uint8_t, (uint8_t *)&t296 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t296 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t296 + 12, 0);
                                                            GM_ST(uint64_t, ((uint8_t *)&t296), t295);
                                                            ((uint8_t *)&t296)[8] = 1;
                                                                t293 = t296;
                                                            }
                                                            F.l66 = t293;
                                                            uint8_t t297 = (uint8_t)((((uint8_t *)&F.l66))[8] != 0);
                                                            if (t297) {
                                                                uint64_t t298 = GM_LD(uint64_t, ((uint8_t *)&F.l66));
                                                                F.l65 = t298;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t299 = F.l65;
                                                            GM_ST(uint64_t, (((uint8_t *)t280) + (uintptr_t)t282 * 8), t299);
                                                            goto gm_lb9;
                                                        }
gm_lb15:;
                                                        {
                                                            uint8_t t300 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t301 = (uint8_t)(t300 == ((uint8_t)8ULL));
                                                            if (!t301) {
                                                                goto gm_lb16;
                                                            }
                                                            void * t302 = F.l6;
                                                            void * t303 = F.l12;
                                                            uint32_t t304 = GM_LD(uint32_t, (((uint8_t *)t303) + 4));
                                                            void * t305 = F.l6;
                                                            void * t306 = F.l12;
                                                            uint32_t t307 = GM_LD(uint32_t, (((uint8_t *)t306) + 8));
                                                            uint64_t t308 = GM_LD(uint64_t, (((uint8_t *)t305) + (uintptr_t)t307 * 8));
                                                            void * t309 = F.l6;
                                                            void * t310 = F.l12;
                                                            uint32_t t311 = GM_LD(uint32_t, (((uint8_t *)t310) + 12));
                                                            uint64_t t312 = GM_LD(uint64_t, (((uint8_t *)t309) + (uintptr_t)t311 * 8));
                                                            uint64_t r313; bool o314 = __builtin_sub_overflow(t308, t312, &r313);
                                                            gm_tf5srh4mp4b3i t315;
                                                            if (o314) {
                                                            gm_tf5srh4mp4b3i t316;
                                                            memset(&t316, 0, sizeof t316);
                                                                t315 = t316;
                                                            } else {
                                                            uint64_t t317 = r313;
                                                            gm_tf5srh4mp4b3i t318;
                                                            GM_ST(uint8_t, (uint8_t *)&t318 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t318 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t318 + 12, 0);
                                                            GM_ST(uint64_t, ((uint8_t *)&t318), t317);
                                                            ((uint8_t *)&t318)[8] = 1;
                                                                t315 = t318;
                                                            }
                                                            F.l68 = t315;
                                                            uint8_t t319 = (uint8_t)((((uint8_t *)&F.l68))[8] != 0);
                                                            if (t319) {
                                                                uint64_t t320 = GM_LD(uint64_t, ((uint8_t *)&F.l68));
                                                                F.l67 = t320;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t321 = F.l67;
                                                            GM_ST(uint64_t, (((uint8_t *)t302) + (uintptr_t)t304 * 8), t321);
                                                            goto gm_lb9;
                                                        }
gm_lb16:;
                                                        {
                                                            uint8_t t322 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t323 = (uint8_t)(t322 == ((uint8_t)9ULL));
                                                            if (!t323) {
                                                                goto gm_lb17;
                                                            }
                                                            void * t324 = F.l6;
                                                            void * t325 = F.l12;
                                                            uint32_t t326 = GM_LD(uint32_t, (((uint8_t *)t325) + 4));
                                                            void * t327 = F.l6;
                                                            void * t328 = F.l12;
                                                            uint32_t t329 = GM_LD(uint32_t, (((uint8_t *)t328) + 8));
                                                            uint64_t t330 = GM_LD(uint64_t, (((uint8_t *)t327) + (uintptr_t)t329 * 8));
                                                            void * t331 = F.l6;
                                                            void * t332 = F.l12;
                                                            uint32_t t333 = GM_LD(uint32_t, (((uint8_t *)t332) + 12));
                                                            uint64_t t334 = GM_LD(uint64_t, (((uint8_t *)t331) + (uintptr_t)t333 * 8));
                                                            uint64_t r335; bool o336 = __builtin_mul_overflow(t330, t334, &r335);
                                                            gm_tf5srh4mp4b3i t337;
                                                            if (o336) {
                                                            gm_tf5srh4mp4b3i t338;
                                                            memset(&t338, 0, sizeof t338);
                                                                t337 = t338;
                                                            } else {
                                                            uint64_t t339 = r335;
                                                            gm_tf5srh4mp4b3i t340;
                                                            GM_ST(uint8_t, (uint8_t *)&t340 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t340 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t340 + 12, 0);
                                                            GM_ST(uint64_t, ((uint8_t *)&t340), t339);
                                                            ((uint8_t *)&t340)[8] = 1;
                                                                t337 = t340;
                                                            }
                                                            F.l70 = t337;
                                                            uint8_t t341 = (uint8_t)((((uint8_t *)&F.l70))[8] != 0);
                                                            if (t341) {
                                                                uint64_t t342 = GM_LD(uint64_t, ((uint8_t *)&F.l70));
                                                                F.l69 = t342;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t343 = F.l69;
                                                            GM_ST(uint64_t, (((uint8_t *)t324) + (uintptr_t)t326 * 8), t343);
                                                            goto gm_lb9;
                                                        }
gm_lb17:;
                                                        {
                                                            uint8_t t344 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t345 = (uint8_t)(t344 == ((uint8_t)10ULL));
                                                            if (!t345) {
                                                                goto gm_lb18;
                                                            }
                                                            void * t346 = F.l6;
                                                            void * t347 = F.l12;
                                                            uint32_t t348 = GM_LD(uint32_t, (((uint8_t *)t347) + 4));
                                                            void * t349 = F.l6;
                                                            void * t350 = F.l12;
                                                            uint32_t t351 = GM_LD(uint32_t, (((uint8_t *)t350) + 8));
                                                            uint64_t t352 = GM_LD(uint64_t, (((uint8_t *)t349) + (uintptr_t)t351 * 8));
                                                            void * t353 = F.l6;
                                                            void * t354 = F.l12;
                                                            uint32_t t355 = GM_LD(uint32_t, (((uint8_t *)t354) + 12));
                                                            uint64_t t356 = GM_LD(uint64_t, (((uint8_t *)t353) + (uintptr_t)t355 * 8));
                                                            uint64_t t357 = (uint64_t)((uint64_t)t352 + (uint64_t)t356);
                                                            GM_ST(uint64_t, (((uint8_t *)t346) + (uintptr_t)t348 * 8), t357);
                                                            goto gm_lb9;
                                                        }
gm_lb18:;
                                                        {
                                                            uint8_t t358 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t359 = (uint8_t)(t358 == ((uint8_t)11ULL));
                                                            if (!t359) {
                                                                goto gm_lb19;
                                                            }
                                                            void * t360 = F.l6;
                                                            void * t361 = F.l12;
                                                            uint32_t t362 = GM_LD(uint32_t, (((uint8_t *)t361) + 4));
                                                            void * t363 = F.l6;
                                                            void * t364 = F.l12;
                                                            uint32_t t365 = GM_LD(uint32_t, (((uint8_t *)t364) + 8));
                                                            uint64_t t366 = GM_LD(uint64_t, (((uint8_t *)t363) + (uintptr_t)t365 * 8));
                                                            void * t367 = F.l6;
                                                            void * t368 = F.l12;
                                                            uint32_t t369 = GM_LD(uint32_t, (((uint8_t *)t368) + 12));
                                                            uint64_t t370 = GM_LD(uint64_t, (((uint8_t *)t367) + (uintptr_t)t369 * 8));
                                                            uint64_t t371 = (uint64_t)((uint64_t)t366 - (uint64_t)t370);
                                                            GM_ST(uint64_t, (((uint8_t *)t360) + (uintptr_t)t362 * 8), t371);
                                                            goto gm_lb9;
                                                        }
gm_lb19:;
                                                        {
                                                            uint8_t t372 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t373 = (uint8_t)(t372 == ((uint8_t)12ULL));
                                                            if (!t373) {
                                                                goto gm_lb20;
                                                            }
                                                            void * t374 = F.l6;
                                                            void * t375 = F.l12;
                                                            uint32_t t376 = GM_LD(uint32_t, (((uint8_t *)t375) + 4));
                                                            void * t377 = F.l6;
                                                            void * t378 = F.l12;
                                                            uint32_t t379 = GM_LD(uint32_t, (((uint8_t *)t378) + 8));
                                                            uint64_t t380 = GM_LD(uint64_t, (((uint8_t *)t377) + (uintptr_t)t379 * 8));
                                                            void * t381 = F.l6;
                                                            void * t382 = F.l12;
                                                            uint32_t t383 = GM_LD(uint32_t, (((uint8_t *)t382) + 12));
                                                            uint64_t t384 = GM_LD(uint64_t, (((uint8_t *)t381) + (uintptr_t)t383 * 8));
                                                            uint64_t t385 = (uint64_t)((uint64_t)t380 * (uint64_t)t384);
                                                            GM_ST(uint64_t, (((uint8_t *)t374) + (uintptr_t)t376 * 8), t385);
                                                            goto gm_lb9;
                                                        }
gm_lb20:;
                                                        {
                                                            uint8_t t386 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t387 = (uint8_t)(t386 == ((uint8_t)13ULL));
                                                            if (!t387) {
                                                                goto gm_lb21;
                                                            }
                                                            void * t388 = F.l6;
                                                            void * t389 = F.l12;
                                                            uint32_t t390 = GM_LD(uint32_t, (((uint8_t *)t389) + 4));
                                                            void * t391 = F.l12;
                                                            uint16_t t392 = GM_LD(uint16_t, (((uint8_t *)t391) + 2));
                                                            uint32_t t393 = (uint32_t)t392;
                                                            void * t394 = F.l6;
                                                            void * t395 = F.l12;
                                                            uint32_t t396 = GM_LD(uint32_t, (((uint8_t *)t395) + 8));
                                                            uint64_t t397 = GM_LD(uint64_t, (((uint8_t *)t394) + (uintptr_t)t396 * 8));
                                                            void * t398 = F.l6;
                                                            void * t399 = F.l12;
                                                            uint32_t t400 = GM_LD(uint32_t, (((uint8_t *)t399) + 12));
                                                            uint64_t t401 = GM_LD(uint64_t, (((uint8_t *)t398) + (uintptr_t)t400 * 8));
                                                            gm_tf5srh4mp4b3i t402 = gm_f_arith32_nhlqegp(((uint8_t)0ULL), ((uint8_t)1), ((uint8_t)0), t393, t397, t401);
                                                            F.l72 = t402;
                                                            uint8_t t403 = (uint8_t)((((uint8_t *)&F.l72))[8] != 0);
                                                            if (t403) {
                                                                uint64_t t404 = GM_LD(uint64_t, ((uint8_t *)&F.l72));
                                                                F.l71 = t404;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t405 = F.l71;
                                                            GM_ST(uint64_t, (((uint8_t *)t388) + (uintptr_t)t390 * 8), t405);
                                                            goto gm_lb9;
                                                        }
gm_lb21:;
                                                        {
                                                            uint8_t t406 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t407 = (uint8_t)(t406 == ((uint8_t)14ULL));
                                                            if (!t407) {
                                                                goto gm_lb22;
                                                            }
                                                            void * t408 = F.l6;
                                                            void * t409 = F.l12;
                                                            uint32_t t410 = GM_LD(uint32_t, (((uint8_t *)t409) + 4));
                                                            void * t411 = F.l12;
                                                            uint16_t t412 = GM_LD(uint16_t, (((uint8_t *)t411) + 2));
                                                            uint32_t t413 = (uint32_t)t412;
                                                            void * t414 = F.l6;
                                                            void * t415 = F.l12;
                                                            uint32_t t416 = GM_LD(uint32_t, (((uint8_t *)t415) + 8));
                                                            uint64_t t417 = GM_LD(uint64_t, (((uint8_t *)t414) + (uintptr_t)t416 * 8));
                                                            void * t418 = F.l6;
                                                            void * t419 = F.l12;
                                                            uint32_t t420 = GM_LD(uint32_t, (((uint8_t *)t419) + 12));
                                                            uint64_t t421 = GM_LD(uint64_t, (((uint8_t *)t418) + (uintptr_t)t420 * 8));
                                                            gm_tf5srh4mp4b3i t422 = gm_f_arith32_nhlqegp(((uint8_t)1ULL), ((uint8_t)1), ((uint8_t)0), t413, t417, t421);
                                                            F.l74 = t422;
                                                            uint8_t t423 = (uint8_t)((((uint8_t *)&F.l74))[8] != 0);
                                                            if (t423) {
                                                                uint64_t t424 = GM_LD(uint64_t, ((uint8_t *)&F.l74));
                                                                F.l73 = t424;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t425 = F.l73;
                                                            GM_ST(uint64_t, (((uint8_t *)t408) + (uintptr_t)t410 * 8), t425);
                                                            goto gm_lb9;
                                                        }
gm_lb22:;
                                                        {
                                                            uint8_t t426 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t427 = (uint8_t)(t426 == ((uint8_t)15ULL));
                                                            if (!t427) {
                                                                goto gm_lb23;
                                                            }
                                                            void * t428 = F.l6;
                                                            void * t429 = F.l12;
                                                            uint32_t t430 = GM_LD(uint32_t, (((uint8_t *)t429) + 4));
                                                            void * t431 = F.l12;
                                                            uint16_t t432 = GM_LD(uint16_t, (((uint8_t *)t431) + 2));
                                                            uint32_t t433 = (uint32_t)t432;
                                                            void * t434 = F.l6;
                                                            void * t435 = F.l12;
                                                            uint32_t t436 = GM_LD(uint32_t, (((uint8_t *)t435) + 8));
                                                            uint64_t t437 = GM_LD(uint64_t, (((uint8_t *)t434) + (uintptr_t)t436 * 8));
                                                            void * t438 = F.l6;
                                                            void * t439 = F.l12;
                                                            uint32_t t440 = GM_LD(uint32_t, (((uint8_t *)t439) + 12));
                                                            uint64_t t441 = GM_LD(uint64_t, (((uint8_t *)t438) + (uintptr_t)t440 * 8));
                                                            gm_tf5srh4mp4b3i t442 = gm_f_arith32_nhlqegp(((uint8_t)2ULL), ((uint8_t)1), ((uint8_t)0), t433, t437, t441);
                                                            F.l76 = t442;
                                                            uint8_t t443 = (uint8_t)((((uint8_t *)&F.l76))[8] != 0);
                                                            if (t443) {
                                                                uint64_t t444 = GM_LD(uint64_t, ((uint8_t *)&F.l76));
                                                                F.l75 = t444;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t445 = F.l75;
                                                            GM_ST(uint64_t, (((uint8_t *)t428) + (uintptr_t)t430 * 8), t445);
                                                            goto gm_lb9;
                                                        }
gm_lb23:;
                                                        {
                                                            uint8_t t446 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t447 = (uint8_t)(t446 == ((uint8_t)16ULL));
                                                            if (!t447) {
                                                                goto gm_lb24;
                                                            }
                                                            void * t448 = F.l6;
                                                            void * t449 = F.l12;
                                                            uint32_t t450 = GM_LD(uint32_t, (((uint8_t *)t449) + 4));
                                                            void * t451 = F.l12;
                                                            uint16_t t452 = GM_LD(uint16_t, (((uint8_t *)t451) + 2));
                                                            uint32_t t453 = (uint32_t)t452;
                                                            void * t454 = F.l6;
                                                            void * t455 = F.l12;
                                                            uint32_t t456 = GM_LD(uint32_t, (((uint8_t *)t455) + 8));
                                                            uint64_t t457 = GM_LD(uint64_t, (((uint8_t *)t454) + (uintptr_t)t456 * 8));
                                                            void * t458 = F.l6;
                                                            void * t459 = F.l12;
                                                            uint32_t t460 = GM_LD(uint32_t, (((uint8_t *)t459) + 12));
                                                            uint64_t t461 = GM_LD(uint64_t, (((uint8_t *)t458) + (uintptr_t)t460 * 8));
                                                            gm_tf5srh4mp4b3i t462 = gm_f_arith32_nhlqegp(((uint8_t)0ULL), ((uint8_t)0), ((uint8_t)0), t453, t457, t461);
                                                            F.l78 = t462;
                                                            uint8_t t463 = (uint8_t)((((uint8_t *)&F.l78))[8] != 0);
                                                            if (t463) {
                                                                uint64_t t464 = GM_LD(uint64_t, ((uint8_t *)&F.l78));
                                                                F.l77 = t464;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t465 = F.l77;
                                                            GM_ST(uint64_t, (((uint8_t *)t448) + (uintptr_t)t450 * 8), t465);
                                                            goto gm_lb9;
                                                        }
gm_lb24:;
                                                        {
                                                            uint8_t t466 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t467 = (uint8_t)(t466 == ((uint8_t)17ULL));
                                                            if (!t467) {
                                                                goto gm_lb25;
                                                            }
                                                            void * t468 = F.l6;
                                                            void * t469 = F.l12;
                                                            uint32_t t470 = GM_LD(uint32_t, (((uint8_t *)t469) + 4));
                                                            void * t471 = F.l12;
                                                            uint16_t t472 = GM_LD(uint16_t, (((uint8_t *)t471) + 2));
                                                            uint32_t t473 = (uint32_t)t472;
                                                            void * t474 = F.l6;
                                                            void * t475 = F.l12;
                                                            uint32_t t476 = GM_LD(uint32_t, (((uint8_t *)t475) + 8));
                                                            uint64_t t477 = GM_LD(uint64_t, (((uint8_t *)t474) + (uintptr_t)t476 * 8));
                                                            void * t478 = F.l6;
                                                            void * t479 = F.l12;
                                                            uint32_t t480 = GM_LD(uint32_t, (((uint8_t *)t479) + 12));
                                                            uint64_t t481 = GM_LD(uint64_t, (((uint8_t *)t478) + (uintptr_t)t480 * 8));
                                                            gm_tf5srh4mp4b3i t482 = gm_f_arith32_nhlqegp(((uint8_t)1ULL), ((uint8_t)0), ((uint8_t)0), t473, t477, t481);
                                                            F.l80 = t482;
                                                            uint8_t t483 = (uint8_t)((((uint8_t *)&F.l80))[8] != 0);
                                                            if (t483) {
                                                                uint64_t t484 = GM_LD(uint64_t, ((uint8_t *)&F.l80));
                                                                F.l79 = t484;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t485 = F.l79;
                                                            GM_ST(uint64_t, (((uint8_t *)t468) + (uintptr_t)t470 * 8), t485);
                                                            goto gm_lb9;
                                                        }
gm_lb25:;
                                                        {
                                                            uint8_t t486 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t487 = (uint8_t)(t486 == ((uint8_t)18ULL));
                                                            if (!t487) {
                                                                goto gm_lb26;
                                                            }
                                                            void * t488 = F.l6;
                                                            void * t489 = F.l12;
                                                            uint32_t t490 = GM_LD(uint32_t, (((uint8_t *)t489) + 4));
                                                            void * t491 = F.l12;
                                                            uint16_t t492 = GM_LD(uint16_t, (((uint8_t *)t491) + 2));
                                                            uint32_t t493 = (uint32_t)t492;
                                                            void * t494 = F.l6;
                                                            void * t495 = F.l12;
                                                            uint32_t t496 = GM_LD(uint32_t, (((uint8_t *)t495) + 8));
                                                            uint64_t t497 = GM_LD(uint64_t, (((uint8_t *)t494) + (uintptr_t)t496 * 8));
                                                            void * t498 = F.l6;
                                                            void * t499 = F.l12;
                                                            uint32_t t500 = GM_LD(uint32_t, (((uint8_t *)t499) + 12));
                                                            uint64_t t501 = GM_LD(uint64_t, (((uint8_t *)t498) + (uintptr_t)t500 * 8));
                                                            gm_tf5srh4mp4b3i t502 = gm_f_arith32_nhlqegp(((uint8_t)2ULL), ((uint8_t)0), ((uint8_t)0), t493, t497, t501);
                                                            F.l82 = t502;
                                                            uint8_t t503 = (uint8_t)((((uint8_t *)&F.l82))[8] != 0);
                                                            if (t503) {
                                                                uint64_t t504 = GM_LD(uint64_t, ((uint8_t *)&F.l82));
                                                                F.l81 = t504;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t505 = F.l81;
                                                            GM_ST(uint64_t, (((uint8_t *)t488) + (uintptr_t)t490 * 8), t505);
                                                            goto gm_lb9;
                                                        }
gm_lb26:;
                                                        {
                                                            uint8_t t506 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t507 = (uint8_t)(t506 == ((uint8_t)19ULL));
                                                            if (!t507) {
                                                                goto gm_lb27;
                                                            }
                                                            void * t508 = F.l6;
                                                            void * t509 = F.l12;
                                                            uint32_t t510 = GM_LD(uint32_t, (((uint8_t *)t509) + 4));
                                                            void * t511 = F.l6;
                                                            void * t512 = F.l12;
                                                            uint32_t t513 = GM_LD(uint32_t, (((uint8_t *)t512) + 8));
                                                            uint64_t t514 = GM_LD(uint64_t, (((uint8_t *)t511) + (uintptr_t)t513 * 8));
                                                            void * t515 = F.l6;
                                                            void * t516 = F.l12;
                                                            uint32_t t517 = GM_LD(uint32_t, (((uint8_t *)t516) + 12));
                                                            uint64_t t518 = GM_LD(uint64_t, (((uint8_t *)t515) + (uintptr_t)t517 * 8));
                                                            uint64_t t519 = (uint64_t)((uint64_t)t514 + (uint64_t)t518);
                                                            void * t520 = F.l12;
                                                            uint16_t t521 = GM_LD(uint16_t, (((uint8_t *)t520) + 2));
                                                            uint32_t t522 = (uint32_t)t521;
                                                            uint64_t t523 = gm_f_mask64_vvoc1f6(t522);
                                                            uint64_t t524 = (uint64_t)(t519 & t523);
                                                            GM_ST(uint64_t, (((uint8_t *)t508) + (uintptr_t)t510 * 8), t524);
                                                            goto gm_lb9;
                                                        }
gm_lb27:;
                                                        {
                                                            uint8_t t525 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t526 = (uint8_t)(t525 == ((uint8_t)20ULL));
                                                            if (!t526) {
                                                                goto gm_lb28;
                                                            }
                                                            void * t527 = F.l6;
                                                            void * t528 = F.l12;
                                                            uint32_t t529 = GM_LD(uint32_t, (((uint8_t *)t528) + 4));
                                                            void * t530 = F.l6;
                                                            void * t531 = F.l12;
                                                            uint32_t t532 = GM_LD(uint32_t, (((uint8_t *)t531) + 8));
                                                            uint64_t t533 = GM_LD(uint64_t, (((uint8_t *)t530) + (uintptr_t)t532 * 8));
                                                            void * t534 = F.l6;
                                                            void * t535 = F.l12;
                                                            uint32_t t536 = GM_LD(uint32_t, (((uint8_t *)t535) + 12));
                                                            uint64_t t537 = GM_LD(uint64_t, (((uint8_t *)t534) + (uintptr_t)t536 * 8));
                                                            uint64_t t538 = (uint64_t)((uint64_t)t533 - (uint64_t)t537);
                                                            void * t539 = F.l12;
                                                            uint16_t t540 = GM_LD(uint16_t, (((uint8_t *)t539) + 2));
                                                            uint32_t t541 = (uint32_t)t540;
                                                            uint64_t t542 = gm_f_mask64_vvoc1f6(t541);
                                                            uint64_t t543 = (uint64_t)(t538 & t542);
                                                            GM_ST(uint64_t, (((uint8_t *)t527) + (uintptr_t)t529 * 8), t543);
                                                            goto gm_lb9;
                                                        }
gm_lb28:;
                                                        {
                                                            uint8_t t544 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t545 = (uint8_t)(t544 == ((uint8_t)21ULL));
                                                            if (!t545) {
                                                                goto gm_lb29;
                                                            }
                                                            void * t546 = F.l6;
                                                            void * t547 = F.l12;
                                                            uint32_t t548 = GM_LD(uint32_t, (((uint8_t *)t547) + 4));
                                                            void * t549 = F.l6;
                                                            void * t550 = F.l12;
                                                            uint32_t t551 = GM_LD(uint32_t, (((uint8_t *)t550) + 8));
                                                            uint64_t t552 = GM_LD(uint64_t, (((uint8_t *)t549) + (uintptr_t)t551 * 8));
                                                            void * t553 = F.l6;
                                                            void * t554 = F.l12;
                                                            uint32_t t555 = GM_LD(uint32_t, (((uint8_t *)t554) + 12));
                                                            uint64_t t556 = GM_LD(uint64_t, (((uint8_t *)t553) + (uintptr_t)t555 * 8));
                                                            uint64_t t557 = (uint64_t)((uint64_t)t552 * (uint64_t)t556);
                                                            void * t558 = F.l12;
                                                            uint16_t t559 = GM_LD(uint16_t, (((uint8_t *)t558) + 2));
                                                            uint32_t t560 = (uint32_t)t559;
                                                            uint64_t t561 = gm_f_mask64_vvoc1f6(t560);
                                                            uint64_t t562 = (uint64_t)(t557 & t561);
                                                            GM_ST(uint64_t, (((uint8_t *)t546) + (uintptr_t)t548 * 8), t562);
                                                            goto gm_lb9;
                                                        }
gm_lb29:;
                                                        {
                                                            uint8_t t563 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t564 = (uint8_t)(t563 == ((uint8_t)22ULL));
                                                            if (!t564) {
                                                                goto gm_lb30;
                                                            }
                                                            void * t565 = F.l6;
                                                            void * t566 = F.l12;
                                                            uint32_t t567 = GM_LD(uint32_t, (((uint8_t *)t566) + 4));
                                                            void * t568 = F.l6;
                                                            void * t569 = F.l12;
                                                            uint32_t t570 = GM_LD(uint32_t, (((uint8_t *)t569) + 8));
                                                            uint64_t t571 = GM_LD(uint64_t, (((uint8_t *)t568) + (uintptr_t)t570 * 8));
                                                            double t572;
                                                            memset(&t572, 0, sizeof t572); memcpy(&t572, ((uint8_t *)&t571), sizeof t572 < 8 ? sizeof t572 : 8);
                                                            void * t573 = F.l6;
                                                            void * t574 = F.l12;
                                                            uint32_t t575 = GM_LD(uint32_t, (((uint8_t *)t574) + 12));
                                                            uint64_t t576 = GM_LD(uint64_t, (((uint8_t *)t573) + (uintptr_t)t575 * 8));
                                                            double t577;
                                                            memset(&t577, 0, sizeof t577); memcpy(&t577, ((uint8_t *)&t576), sizeof t577 < 8 ? sizeof t577 : 8);
                                                            double t578 = (t572 + t577);
                                                            uint64_t t579;
                                                            memset(&t579, 0, sizeof t579); memcpy(&t579, ((uint8_t *)&t578), sizeof t579 < 8 ? sizeof t579 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t565) + (uintptr_t)t567 * 8), t579);
                                                            goto gm_lb9;
                                                        }
gm_lb30:;
                                                        {
                                                            uint8_t t580 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t581 = (uint8_t)(t580 == ((uint8_t)23ULL));
                                                            if (!t581) {
                                                                goto gm_lb31;
                                                            }
                                                            void * t582 = F.l6;
                                                            void * t583 = F.l12;
                                                            uint32_t t584 = GM_LD(uint32_t, (((uint8_t *)t583) + 4));
                                                            void * t585 = F.l6;
                                                            void * t586 = F.l12;
                                                            uint32_t t587 = GM_LD(uint32_t, (((uint8_t *)t586) + 8));
                                                            uint64_t t588 = GM_LD(uint64_t, (((uint8_t *)t585) + (uintptr_t)t587 * 8));
                                                            double t589;
                                                            memset(&t589, 0, sizeof t589); memcpy(&t589, ((uint8_t *)&t588), sizeof t589 < 8 ? sizeof t589 : 8);
                                                            void * t590 = F.l6;
                                                            void * t591 = F.l12;
                                                            uint32_t t592 = GM_LD(uint32_t, (((uint8_t *)t591) + 12));
                                                            uint64_t t593 = GM_LD(uint64_t, (((uint8_t *)t590) + (uintptr_t)t592 * 8));
                                                            double t594;
                                                            memset(&t594, 0, sizeof t594); memcpy(&t594, ((uint8_t *)&t593), sizeof t594 < 8 ? sizeof t594 : 8);
                                                            double t595 = (t589 - t594);
                                                            uint64_t t596;
                                                            memset(&t596, 0, sizeof t596); memcpy(&t596, ((uint8_t *)&t595), sizeof t596 < 8 ? sizeof t596 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t582) + (uintptr_t)t584 * 8), t596);
                                                            goto gm_lb9;
                                                        }
gm_lb31:;
                                                        {
                                                            uint8_t t597 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t598 = (uint8_t)(t597 == ((uint8_t)24ULL));
                                                            if (!t598) {
                                                                goto gm_lb32;
                                                            }
                                                            void * t599 = F.l6;
                                                            void * t600 = F.l12;
                                                            uint32_t t601 = GM_LD(uint32_t, (((uint8_t *)t600) + 4));
                                                            void * t602 = F.l6;
                                                            void * t603 = F.l12;
                                                            uint32_t t604 = GM_LD(uint32_t, (((uint8_t *)t603) + 8));
                                                            uint64_t t605 = GM_LD(uint64_t, (((uint8_t *)t602) + (uintptr_t)t604 * 8));
                                                            double t606;
                                                            memset(&t606, 0, sizeof t606); memcpy(&t606, ((uint8_t *)&t605), sizeof t606 < 8 ? sizeof t606 : 8);
                                                            void * t607 = F.l6;
                                                            void * t608 = F.l12;
                                                            uint32_t t609 = GM_LD(uint32_t, (((uint8_t *)t608) + 12));
                                                            uint64_t t610 = GM_LD(uint64_t, (((uint8_t *)t607) + (uintptr_t)t609 * 8));
                                                            double t611;
                                                            memset(&t611, 0, sizeof t611); memcpy(&t611, ((uint8_t *)&t610), sizeof t611 < 8 ? sizeof t611 : 8);
                                                            double t612 = (t606 * t611);
                                                            uint64_t t613;
                                                            memset(&t613, 0, sizeof t613); memcpy(&t613, ((uint8_t *)&t612), sizeof t613 < 8 ? sizeof t613 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t599) + (uintptr_t)t601 * 8), t613);
                                                            goto gm_lb9;
                                                        }
gm_lb32:;
                                                        {
                                                            uint8_t t614 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t615 = (uint8_t)(t614 == ((uint8_t)25ULL));
                                                            if (!t615) {
                                                                goto gm_lb33;
                                                            }
                                                            void * t616 = F.l6;
                                                            void * t617 = F.l12;
                                                            uint32_t t618 = GM_LD(uint32_t, (((uint8_t *)t617) + 4));
                                                            void * t619 = F.l6;
                                                            void * t620 = F.l12;
                                                            uint32_t t621 = GM_LD(uint32_t, (((uint8_t *)t620) + 8));
                                                            uint64_t t622 = GM_LD(uint64_t, (((uint8_t *)t619) + (uintptr_t)t621 * 8));
                                                            double t623;
                                                            memset(&t623, 0, sizeof t623); memcpy(&t623, ((uint8_t *)&t622), sizeof t623 < 8 ? sizeof t623 : 8);
                                                            void * t624 = F.l6;
                                                            void * t625 = F.l12;
                                                            uint32_t t626 = GM_LD(uint32_t, (((uint8_t *)t625) + 12));
                                                            uint64_t t627 = GM_LD(uint64_t, (((uint8_t *)t624) + (uintptr_t)t626 * 8));
                                                            double t628;
                                                            memset(&t628, 0, sizeof t628); memcpy(&t628, ((uint8_t *)&t627), sizeof t628 < 8 ? sizeof t628 : 8);
                                                            double t629 = (t623 / t628);
                                                            uint64_t t630;
                                                            memset(&t630, 0, sizeof t630); memcpy(&t630, ((uint8_t *)&t629), sizeof t630 < 8 ? sizeof t630 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t616) + (uintptr_t)t618 * 8), t630);
                                                            goto gm_lb9;
                                                        }
gm_lb33:;
                                                        {
                                                            uint8_t t631 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t632 = (uint8_t)(t631 == ((uint8_t)26ULL));
                                                            if (!t632) {
                                                                goto gm_lb34;
                                                            }
                                                            void * t633 = F.l6;
                                                            void * t634 = F.l12;
                                                            uint32_t t635 = GM_LD(uint32_t, (((uint8_t *)t634) + 4));
                                                            void * t636 = F.l6;
                                                            void * t637 = F.l12;
                                                            uint32_t t638 = GM_LD(uint32_t, (((uint8_t *)t637) + 8));
                                                            uint64_t t639 = GM_LD(uint64_t, (((uint8_t *)t636) + (uintptr_t)t638 * 8));
                                                            void * t640 = F.l6;
                                                            void * t641 = F.l12;
                                                            uint32_t t642 = GM_LD(uint32_t, (((uint8_t *)t641) + 12));
                                                            uint64_t t643 = GM_LD(uint64_t, (((uint8_t *)t640) + (uintptr_t)t642 * 8));
                                                            uint64_t t644 = (uint64_t)(t639 & t643);
                                                            GM_ST(uint64_t, (((uint8_t *)t633) + (uintptr_t)t635 * 8), t644);
                                                            goto gm_lb9;
                                                        }
gm_lb34:;
                                                        {
                                                            uint8_t t645 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t646 = (uint8_t)(t645 == ((uint8_t)27ULL));
                                                            if (!t646) {
                                                                goto gm_lb35;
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
                                                            uint64_t t658 = (uint64_t)(t653 | t657);
                                                            GM_ST(uint64_t, (((uint8_t *)t647) + (uintptr_t)t649 * 8), t658);
                                                            goto gm_lb9;
                                                        }
gm_lb35:;
                                                        {
                                                            uint8_t t659 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t660 = (uint8_t)(t659 == ((uint8_t)28ULL));
                                                            if (!t660) {
                                                                goto gm_lb36;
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
                                                            uint64_t t672 = (uint64_t)(t667 ^ t671);
                                                            GM_ST(uint64_t, (((uint8_t *)t661) + (uintptr_t)t663 * 8), t672);
                                                            goto gm_lb9;
                                                        }
gm_lb36:;
                                                        {
                                                            uint8_t t673 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t674 = (uint8_t)(t673 == ((uint8_t)29ULL));
                                                            if (!t674) {
                                                                goto gm_lb37;
                                                            }
                                                            void * t675 = F.l6;
                                                            void * t676 = F.l12;
                                                            uint32_t t677 = GM_LD(uint32_t, (((uint8_t *)t676) + 4));
                                                            void * t678 = (void *)(((uint8_t *)t675) + (uintptr_t)t677 * 8);
                                                            F.l16 = t678;
                                                            void * t679 = F.l16;
                                                            void * t680 = F.l16;
                                                            uint64_t t681 = GM_LD(uint64_t, ((uint8_t *)t680));
                                                            void * t682 = F.l12;
                                                            uint32_t t683 = GM_LD(uint32_t, (((uint8_t *)t682) + 8));
                                                            uint64_t t684 = (uint64_t)t683;
                                                            void * t685 = F.l12;
                                                            uint32_t t686 = GM_LD(uint32_t, (((uint8_t *)t685) + 12));
                                                            uint64_t t687 = (uint64_t)t686;
                                                            unsigned __int128 n688 = (unsigned __int128)((uint64_t)32ULL);
                                                            if (n688 >= 64) gm_trap_shift((uint64_t)n688, "u64", gm_srcgc0h5so8ul3j, 329, 54);
                                                            uint64_t t689 = (uint64_t)((uint64_t)t687 << (int)n688);
                                                            uint64_t t690 = (uint64_t)(t684 | t689);
                                                            uint64_t t691 = (uint64_t)((uint64_t)t681 + (uint64_t)t690);
                                                            GM_ST(uint64_t, ((uint8_t *)t679), t691);
                                                            goto gm_lb9;
                                                        }
gm_lb37:;
                                                    }
                                                    {
                                                        {
                                                            uint8_t t692 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t693 = (uint8_t)(t692 == ((uint8_t)30ULL));
                                                            if (!t693) {
                                                                goto gm_lb38;
                                                            }
                                                            void * t694 = F.l6;
                                                            void * t695 = F.l12;
                                                            uint32_t t696 = GM_LD(uint32_t, (((uint8_t *)t695) + 4));
                                                            void * t697 = F.l6;
                                                            void * t698 = F.l12;
                                                            uint32_t t699 = GM_LD(uint32_t, (((uint8_t *)t698) + 8));
                                                            uint64_t t700 = GM_LD(uint64_t, (((uint8_t *)t697) + (uintptr_t)t699 * 8));
                                                            uint8_t t701 = ((t700 == ((uint64_t)0ULL)));
                                                            if (t701) {
                                                                F.l83 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l83 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t702 = F.l83;
                                                            GM_ST(uint64_t, (((uint8_t *)t694) + (uintptr_t)t696 * 8), t702);
                                                            goto gm_lb9;
                                                        }
gm_lb38:;
                                                        {
                                                            uint8_t t703 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t704 = (uint8_t)(t703 == ((uint8_t)31ULL));
                                                            if (!t704) {
                                                                goto gm_lb39;
                                                            }
                                                            void * t705 = F.l6;
                                                            void * t706 = F.l12;
                                                            uint32_t t707 = GM_LD(uint32_t, (((uint8_t *)t706) + 4));
                                                            void * t708 = F.l6;
                                                            void * t709 = F.l12;
                                                            uint32_t t710 = GM_LD(uint32_t, (((uint8_t *)t709) + 8));
                                                            uint64_t t711 = GM_LD(uint64_t, (((uint8_t *)t708) + (uintptr_t)t710 * 8));
                                                            void * t712 = F.l12;
                                                            uint16_t t713 = GM_LD(uint16_t, (((uint8_t *)t712) + 2));
                                                            uint32_t t714 = (uint32_t)t713;
                                                            uint64_t t715 = gm_f_mask64_vvoc1f6(t714);
                                                            uint64_t t716 = (uint64_t)(t711 & t715);
                                                            GM_ST(uint64_t, (((uint8_t *)t705) + (uintptr_t)t707 * 8), t716);
                                                            goto gm_lb9;
                                                        }
gm_lb39:;
                                                        {
                                                            uint8_t t717 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t718 = (uint8_t)(t717 == ((uint8_t)32ULL));
                                                            if (!t718) {
                                                                goto gm_lb40;
                                                            }
                                                            void * t719 = F.l6;
                                                            void * t720 = F.l12;
                                                            uint32_t t721 = GM_LD(uint32_t, (((uint8_t *)t720) + 4));
                                                            void * t722 = F.l6;
                                                            void * t723 = F.l12;
                                                            uint32_t t724 = GM_LD(uint32_t, (((uint8_t *)t723) + 8));
                                                            uint64_t t725 = GM_LD(uint64_t, (((uint8_t *)t722) + (uintptr_t)t724 * 8));
                                                            void * t726 = F.l12;
                                                            uint8_t t727 = GM_LD(uint8_t, (((uint8_t *)t726) + 1));
                                                            uint32_t t728 = (uint32_t)t727;
                                                            int64_t t729 = gm_f_sext_g6f00aa(t725, t728);
                                                            uint64_t t730;
                                                            memset(&t730, 0, sizeof t730); memcpy(&t730, ((uint8_t *)&t729), sizeof t730 < 8 ? sizeof t730 : 8);
                                                            void * t731 = F.l12;
                                                            uint16_t t732 = GM_LD(uint16_t, (((uint8_t *)t731) + 2));
                                                            uint32_t t733 = (uint32_t)t732;
                                                            uint64_t t734 = gm_f_mask64_vvoc1f6(t733);
                                                            uint64_t t735 = (uint64_t)(t730 & t734);
                                                            GM_ST(uint64_t, (((uint8_t *)t719) + (uintptr_t)t721 * 8), t735);
                                                            goto gm_lb9;
                                                        }
gm_lb40:;
                                                        {
                                                            uint8_t t736 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t737 = (uint8_t)(t736 == ((uint8_t)33ULL));
                                                            if (!t737) {
                                                                goto gm_lb41;
                                                            }
                                                            void * t738 = F.l6;
                                                            void * t739 = F.l12;
                                                            uint32_t t740 = GM_LD(uint32_t, (((uint8_t *)t739) + 4));
                                                            void * t741 = F.l6;
                                                            void * t742 = F.l12;
                                                            uint32_t t743 = GM_LD(uint32_t, (((uint8_t *)t742) + 8));
                                                            uint64_t t744 = GM_LD(uint64_t, (((uint8_t *)t741) + (uintptr_t)t743 * 8));
                                                            void * t745 = F.l6;
                                                            void * t746 = F.l12;
                                                            uint32_t t747 = GM_LD(uint32_t, (((uint8_t *)t746) + 12));
                                                            uint64_t t748 = GM_LD(uint64_t, (((uint8_t *)t745) + (uintptr_t)t747 * 8));
                                                            uint8_t t749 = (t744 < t748);
                                                            if (t749) {
                                                                F.l84 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l84 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t750 = F.l84;
                                                            GM_ST(uint64_t, (((uint8_t *)t738) + (uintptr_t)t740 * 8), t750);
                                                            goto gm_lb9;
                                                        }
gm_lb41:;
                                                        {
                                                            uint8_t t751 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t752 = (uint8_t)(t751 == ((uint8_t)34ULL));
                                                            if (!t752) {
                                                                goto gm_lb42;
                                                            }
                                                            void * t753 = F.l6;
                                                            void * t754 = F.l12;
                                                            uint32_t t755 = GM_LD(uint32_t, (((uint8_t *)t754) + 4));
                                                            void * t756 = F.l6;
                                                            void * t757 = F.l12;
                                                            uint32_t t758 = GM_LD(uint32_t, (((uint8_t *)t757) + 8));
                                                            uint64_t t759 = GM_LD(uint64_t, (((uint8_t *)t756) + (uintptr_t)t758 * 8));
                                                            void * t760 = F.l6;
                                                            void * t761 = F.l12;
                                                            uint32_t t762 = GM_LD(uint32_t, (((uint8_t *)t761) + 12));
                                                            uint64_t t763 = GM_LD(uint64_t, (((uint8_t *)t760) + (uintptr_t)t762 * 8));
                                                            uint8_t t764 = (t759 <= t763);
                                                            if (t764) {
                                                                F.l85 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l85 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t765 = F.l85;
                                                            GM_ST(uint64_t, (((uint8_t *)t753) + (uintptr_t)t755 * 8), t765);
                                                            goto gm_lb9;
                                                        }
gm_lb42:;
                                                        {
                                                            uint8_t t766 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t767 = (uint8_t)(t766 == ((uint8_t)35ULL));
                                                            if (!t767) {
                                                                goto gm_lb43;
                                                            }
                                                            void * t768 = F.l6;
                                                            void * t769 = F.l12;
                                                            uint32_t t770 = GM_LD(uint32_t, (((uint8_t *)t769) + 4));
                                                            void * t771 = F.l6;
                                                            void * t772 = F.l12;
                                                            uint32_t t773 = GM_LD(uint32_t, (((uint8_t *)t772) + 8));
                                                            uint64_t t774 = GM_LD(uint64_t, (((uint8_t *)t771) + (uintptr_t)t773 * 8));
                                                            int64_t t775;
                                                            memset(&t775, 0, sizeof t775); memcpy(&t775, ((uint8_t *)&t774), sizeof t775 < 8 ? sizeof t775 : 8);
                                                            void * t776 = F.l6;
                                                            void * t777 = F.l12;
                                                            uint32_t t778 = GM_LD(uint32_t, (((uint8_t *)t777) + 12));
                                                            uint64_t t779 = GM_LD(uint64_t, (((uint8_t *)t776) + (uintptr_t)t778 * 8));
                                                            int64_t t780;
                                                            memset(&t780, 0, sizeof t780); memcpy(&t780, ((uint8_t *)&t779), sizeof t780 < 8 ? sizeof t780 : 8);
                                                            uint8_t t781 = (t775 < t780);
                                                            if (t781) {
                                                                F.l86 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l86 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t782 = F.l86;
                                                            GM_ST(uint64_t, (((uint8_t *)t768) + (uintptr_t)t770 * 8), t782);
                                                            goto gm_lb9;
                                                        }
gm_lb43:;
                                                        {
                                                            uint8_t t783 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t784 = (uint8_t)(t783 == ((uint8_t)36ULL));
                                                            if (!t784) {
                                                                goto gm_lb44;
                                                            }
                                                            void * t785 = F.l6;
                                                            void * t786 = F.l12;
                                                            uint32_t t787 = GM_LD(uint32_t, (((uint8_t *)t786) + 4));
                                                            void * t788 = F.l6;
                                                            void * t789 = F.l12;
                                                            uint32_t t790 = GM_LD(uint32_t, (((uint8_t *)t789) + 8));
                                                            uint64_t t791 = GM_LD(uint64_t, (((uint8_t *)t788) + (uintptr_t)t790 * 8));
                                                            int64_t t792;
                                                            memset(&t792, 0, sizeof t792); memcpy(&t792, ((uint8_t *)&t791), sizeof t792 < 8 ? sizeof t792 : 8);
                                                            void * t793 = F.l6;
                                                            void * t794 = F.l12;
                                                            uint32_t t795 = GM_LD(uint32_t, (((uint8_t *)t794) + 12));
                                                            uint64_t t796 = GM_LD(uint64_t, (((uint8_t *)t793) + (uintptr_t)t795 * 8));
                                                            int64_t t797;
                                                            memset(&t797, 0, sizeof t797); memcpy(&t797, ((uint8_t *)&t796), sizeof t797 < 8 ? sizeof t797 : 8);
                                                            uint8_t t798 = (t792 <= t797);
                                                            if (t798) {
                                                                F.l87 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l87 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t799 = F.l87;
                                                            GM_ST(uint64_t, (((uint8_t *)t785) + (uintptr_t)t787 * 8), t799);
                                                            goto gm_lb9;
                                                        }
gm_lb44:;
                                                        {
                                                            uint8_t t800 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t801 = (uint8_t)(t800 == ((uint8_t)37ULL));
                                                            if (!t801) {
                                                                goto gm_lb45;
                                                            }
                                                            void * t802 = F.l6;
                                                            void * t803 = F.l12;
                                                            uint32_t t804 = GM_LD(uint32_t, (((uint8_t *)t803) + 4));
                                                            void * t805 = F.l6;
                                                            void * t806 = F.l12;
                                                            uint32_t t807 = GM_LD(uint32_t, (((uint8_t *)t806) + 8));
                                                            uint64_t t808 = GM_LD(uint64_t, (((uint8_t *)t805) + (uintptr_t)t807 * 8));
                                                            void * t809 = F.l12;
                                                            uint16_t t810 = GM_LD(uint16_t, (((uint8_t *)t809) + 2));
                                                            uint32_t t811 = (uint32_t)t810;
                                                            int64_t t812 = gm_f_sext_g6f00aa(t808, t811);
                                                            void * t813 = F.l6;
                                                            void * t814 = F.l12;
                                                            uint32_t t815 = GM_LD(uint32_t, (((uint8_t *)t814) + 12));
                                                            uint64_t t816 = GM_LD(uint64_t, (((uint8_t *)t813) + (uintptr_t)t815 * 8));
                                                            void * t817 = F.l12;
                                                            uint16_t t818 = GM_LD(uint16_t, (((uint8_t *)t817) + 2));
                                                            uint32_t t819 = (uint32_t)t818;
                                                            int64_t t820 = gm_f_sext_g6f00aa(t816, t819);
                                                            uint8_t t821 = (t812 < t820);
                                                            if (t821) {
                                                                F.l88 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l88 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t822 = F.l88;
                                                            GM_ST(uint64_t, (((uint8_t *)t802) + (uintptr_t)t804 * 8), t822);
                                                            goto gm_lb9;
                                                        }
gm_lb45:;
                                                        {
                                                            uint8_t t823 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t824 = (uint8_t)(t823 == ((uint8_t)38ULL));
                                                            if (!t824) {
                                                                goto gm_lb46;
                                                            }
                                                            void * t825 = F.l6;
                                                            void * t826 = F.l12;
                                                            uint32_t t827 = GM_LD(uint32_t, (((uint8_t *)t826) + 4));
                                                            void * t828 = F.l6;
                                                            void * t829 = F.l12;
                                                            uint32_t t830 = GM_LD(uint32_t, (((uint8_t *)t829) + 8));
                                                            uint64_t t831 = GM_LD(uint64_t, (((uint8_t *)t828) + (uintptr_t)t830 * 8));
                                                            void * t832 = F.l12;
                                                            uint16_t t833 = GM_LD(uint16_t, (((uint8_t *)t832) + 2));
                                                            uint32_t t834 = (uint32_t)t833;
                                                            int64_t t835 = gm_f_sext_g6f00aa(t831, t834);
                                                            void * t836 = F.l6;
                                                            void * t837 = F.l12;
                                                            uint32_t t838 = GM_LD(uint32_t, (((uint8_t *)t837) + 12));
                                                            uint64_t t839 = GM_LD(uint64_t, (((uint8_t *)t836) + (uintptr_t)t838 * 8));
                                                            void * t840 = F.l12;
                                                            uint16_t t841 = GM_LD(uint16_t, (((uint8_t *)t840) + 2));
                                                            uint32_t t842 = (uint32_t)t841;
                                                            int64_t t843 = gm_f_sext_g6f00aa(t839, t842);
                                                            uint8_t t844 = (t835 <= t843);
                                                            if (t844) {
                                                                F.l89 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l89 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t845 = F.l89;
                                                            GM_ST(uint64_t, (((uint8_t *)t825) + (uintptr_t)t827 * 8), t845);
                                                            goto gm_lb9;
                                                        }
gm_lb46:;
                                                        {
                                                            uint8_t t846 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t847 = (uint8_t)(t846 == ((uint8_t)39ULL));
                                                            if (!t847) {
                                                                goto gm_lb47;
                                                            }
                                                            void * t848 = F.l6;
                                                            void * t849 = F.l12;
                                                            uint32_t t850 = GM_LD(uint32_t, (((uint8_t *)t849) + 4));
                                                            void * t851 = F.l6;
                                                            void * t852 = F.l12;
                                                            uint32_t t853 = GM_LD(uint32_t, (((uint8_t *)t852) + 8));
                                                            uint64_t t854 = GM_LD(uint64_t, (((uint8_t *)t851) + (uintptr_t)t853 * 8));
                                                            double t855;
                                                            memset(&t855, 0, sizeof t855); memcpy(&t855, ((uint8_t *)&t854), sizeof t855 < 8 ? sizeof t855 : 8);
                                                            void * t856 = F.l6;
                                                            void * t857 = F.l12;
                                                            uint32_t t858 = GM_LD(uint32_t, (((uint8_t *)t857) + 12));
                                                            uint64_t t859 = GM_LD(uint64_t, (((uint8_t *)t856) + (uintptr_t)t858 * 8));
                                                            double t860;
                                                            memset(&t860, 0, sizeof t860); memcpy(&t860, ((uint8_t *)&t859), sizeof t860 < 8 ? sizeof t860 : 8);
                                                            uint8_t t861 = (t855 < t860);
                                                            if (t861) {
                                                                F.l90 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l90 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t862 = F.l90;
                                                            GM_ST(uint64_t, (((uint8_t *)t848) + (uintptr_t)t850 * 8), t862);
                                                            goto gm_lb9;
                                                        }
gm_lb47:;
                                                        {
                                                            uint8_t t863 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t864 = (uint8_t)(t863 == ((uint8_t)40ULL));
                                                            if (!t864) {
                                                                goto gm_lb48;
                                                            }
                                                            void * t865 = F.l6;
                                                            void * t866 = F.l12;
                                                            uint32_t t867 = GM_LD(uint32_t, (((uint8_t *)t866) + 4));
                                                            void * t868 = F.l6;
                                                            void * t869 = F.l12;
                                                            uint32_t t870 = GM_LD(uint32_t, (((uint8_t *)t869) + 8));
                                                            uint64_t t871 = GM_LD(uint64_t, (((uint8_t *)t868) + (uintptr_t)t870 * 8));
                                                            double t872;
                                                            memset(&t872, 0, sizeof t872); memcpy(&t872, ((uint8_t *)&t871), sizeof t872 < 8 ? sizeof t872 : 8);
                                                            void * t873 = F.l6;
                                                            void * t874 = F.l12;
                                                            uint32_t t875 = GM_LD(uint32_t, (((uint8_t *)t874) + 12));
                                                            uint64_t t876 = GM_LD(uint64_t, (((uint8_t *)t873) + (uintptr_t)t875 * 8));
                                                            double t877;
                                                            memset(&t877, 0, sizeof t877); memcpy(&t877, ((uint8_t *)&t876), sizeof t877 < 8 ? sizeof t877 : 8);
                                                            uint8_t t878 = (t872 <= t877);
                                                            if (t878) {
                                                                F.l91 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l91 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t879 = F.l91;
                                                            GM_ST(uint64_t, (((uint8_t *)t865) + (uintptr_t)t867 * 8), t879);
                                                            goto gm_lb9;
                                                        }
gm_lb48:;
                                                        {
                                                            uint8_t t880 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t881 = (uint8_t)(t880 == ((uint8_t)41ULL));
                                                            if (!t881) {
                                                                goto gm_lb49;
                                                            }
                                                            void * t882 = F.l6;
                                                            void * t883 = F.l12;
                                                            uint32_t t884 = GM_LD(uint32_t, (((uint8_t *)t883) + 4));
                                                            void * t885 = F.l6;
                                                            void * t886 = F.l12;
                                                            uint32_t t887 = GM_LD(uint32_t, (((uint8_t *)t886) + 8));
                                                            uint64_t t888 = GM_LD(uint64_t, (((uint8_t *)t885) + (uintptr_t)t887 * 8));
                                                            void * t889 = F.l6;
                                                            void * t890 = F.l12;
                                                            uint32_t t891 = GM_LD(uint32_t, (((uint8_t *)t890) + 12));
                                                            uint64_t t892 = GM_LD(uint64_t, (((uint8_t *)t889) + (uintptr_t)t891 * 8));
                                                            uint8_t t893 = ((t888 == t892));
                                                            if (t893) {
                                                                F.l92 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l92 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t894 = F.l92;
                                                            GM_ST(uint64_t, (((uint8_t *)t882) + (uintptr_t)t884 * 8), t894);
                                                            goto gm_lb9;
                                                        }
gm_lb49:;
                                                        {
                                                            uint8_t t895 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t896 = (uint8_t)(t895 == ((uint8_t)42ULL));
                                                            if (!t896) {
                                                                goto gm_lb50;
                                                            }
                                                            void * t897 = F.l6;
                                                            void * t898 = F.l12;
                                                            uint32_t t899 = GM_LD(uint32_t, (((uint8_t *)t898) + 4));
                                                            void * t900 = F.l6;
                                                            void * t901 = F.l12;
                                                            uint32_t t902 = GM_LD(uint32_t, (((uint8_t *)t901) + 8));
                                                            uint64_t t903 = GM_LD(uint64_t, (((uint8_t *)t900) + (uintptr_t)t902 * 8));
                                                            void * t904 = F.l6;
                                                            void * t905 = F.l12;
                                                            uint32_t t906 = GM_LD(uint32_t, (((uint8_t *)t905) + 12));
                                                            uint64_t t907 = GM_LD(uint64_t, (((uint8_t *)t904) + (uintptr_t)t906 * 8));
                                                            uint8_t t908 = ((t903 == t907));
                                                            if (t908) {
                                                                F.l93 = ((uint64_t)0ULL);
                                                            } else {
                                                                F.l93 = ((uint64_t)1ULL);
                                                            }
                                                            uint64_t t909 = F.l93;
                                                            GM_ST(uint64_t, (((uint8_t *)t897) + (uintptr_t)t899 * 8), t909);
                                                            goto gm_lb9;
                                                        }
gm_lb50:;
                                                        {
                                                            uint8_t t910 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t911 = (uint8_t)(t910 == ((uint8_t)43ULL));
                                                            if (!t911) {
                                                                goto gm_lb51;
                                                            }
                                                            void * t912 = F.l6;
                                                            void * t913 = F.l12;
                                                            uint32_t t914 = GM_LD(uint32_t, (((uint8_t *)t913) + 4));
                                                            uint64_t t915 = GM_LD(uint64_t, (((uint8_t *)t912) + (uintptr_t)t914 * 8));
                                                            void * t916 = F.l6;
                                                            void * t917 = F.l12;
                                                            uint32_t t918 = GM_LD(uint32_t, (((uint8_t *)t917) + 8));
                                                            uint64_t t919 = GM_LD(uint64_t, (((uint8_t *)t916) + (uintptr_t)t918 * 8));
                                                            uint8_t t920 = (t915 < t919);
                                                            uint8_t t921 = (uint8_t)!t920;
                                                            if (t921) {
                                                                void * t922 = F.l7;
                                                                void * t923 = F.l12;
                                                                uint32_t t924 = GM_LD(uint32_t, (((uint8_t *)t923) + 12));
                                                                uint64_t t925 = (uint64_t)t924;
                                                                void * t926 = gm_f_bc_at_91tc4br(t922, t925);
                                                                F.l9 = t926;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb51:;
                                                        {
                                                            uint8_t t927 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t928 = (uint8_t)(t927 == ((uint8_t)44ULL));
                                                            if (!t928) {
                                                                goto gm_lb52;
                                                            }
                                                            void * t929 = F.l6;
                                                            void * t930 = F.l12;
                                                            uint32_t t931 = GM_LD(uint32_t, (((uint8_t *)t930) + 4));
                                                            uint64_t t932 = GM_LD(uint64_t, (((uint8_t *)t929) + (uintptr_t)t931 * 8));
                                                            void * t933 = F.l6;
                                                            void * t934 = F.l12;
                                                            uint32_t t935 = GM_LD(uint32_t, (((uint8_t *)t934) + 8));
                                                            uint64_t t936 = GM_LD(uint64_t, (((uint8_t *)t933) + (uintptr_t)t935 * 8));
                                                            uint8_t t937 = (t932 <= t936);
                                                            uint8_t t938 = (uint8_t)!t937;
                                                            if (t938) {
                                                                void * t939 = F.l7;
                                                                void * t940 = F.l12;
                                                                uint32_t t941 = GM_LD(uint32_t, (((uint8_t *)t940) + 12));
                                                                uint64_t t942 = (uint64_t)t941;
                                                                void * t943 = gm_f_bc_at_91tc4br(t939, t942);
                                                                F.l9 = t943;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb52:;
                                                        {
                                                            uint8_t t944 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t945 = (uint8_t)(t944 == ((uint8_t)45ULL));
                                                            if (!t945) {
                                                                goto gm_lb53;
                                                            }
                                                            void * t946 = F.l6;
                                                            void * t947 = F.l12;
                                                            uint32_t t948 = GM_LD(uint32_t, (((uint8_t *)t947) + 4));
                                                            uint64_t t949 = GM_LD(uint64_t, (((uint8_t *)t946) + (uintptr_t)t948 * 8));
                                                            int64_t t950;
                                                            memset(&t950, 0, sizeof t950); memcpy(&t950, ((uint8_t *)&t949), sizeof t950 < 8 ? sizeof t950 : 8);
                                                            void * t951 = F.l6;
                                                            void * t952 = F.l12;
                                                            uint32_t t953 = GM_LD(uint32_t, (((uint8_t *)t952) + 8));
                                                            uint64_t t954 = GM_LD(uint64_t, (((uint8_t *)t951) + (uintptr_t)t953 * 8));
                                                            int64_t t955;
                                                            memset(&t955, 0, sizeof t955); memcpy(&t955, ((uint8_t *)&t954), sizeof t955 < 8 ? sizeof t955 : 8);
                                                            uint8_t t956 = (t950 < t955);
                                                            uint8_t t957 = (uint8_t)!t956;
                                                            if (t957) {
                                                                void * t958 = F.l7;
                                                                void * t959 = F.l12;
                                                                uint32_t t960 = GM_LD(uint32_t, (((uint8_t *)t959) + 12));
                                                                uint64_t t961 = (uint64_t)t960;
                                                                void * t962 = gm_f_bc_at_91tc4br(t958, t961);
                                                                F.l9 = t962;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb53:;
                                                        {
                                                            uint8_t t963 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t964 = (uint8_t)(t963 == ((uint8_t)46ULL));
                                                            if (!t964) {
                                                                goto gm_lb54;
                                                            }
                                                            void * t965 = F.l6;
                                                            void * t966 = F.l12;
                                                            uint32_t t967 = GM_LD(uint32_t, (((uint8_t *)t966) + 4));
                                                            uint64_t t968 = GM_LD(uint64_t, (((uint8_t *)t965) + (uintptr_t)t967 * 8));
                                                            int64_t t969;
                                                            memset(&t969, 0, sizeof t969); memcpy(&t969, ((uint8_t *)&t968), sizeof t969 < 8 ? sizeof t969 : 8);
                                                            void * t970 = F.l6;
                                                            void * t971 = F.l12;
                                                            uint32_t t972 = GM_LD(uint32_t, (((uint8_t *)t971) + 8));
                                                            uint64_t t973 = GM_LD(uint64_t, (((uint8_t *)t970) + (uintptr_t)t972 * 8));
                                                            int64_t t974;
                                                            memset(&t974, 0, sizeof t974); memcpy(&t974, ((uint8_t *)&t973), sizeof t974 < 8 ? sizeof t974 : 8);
                                                            uint8_t t975 = (t969 <= t974);
                                                            uint8_t t976 = (uint8_t)!t975;
                                                            if (t976) {
                                                                void * t977 = F.l7;
                                                                void * t978 = F.l12;
                                                                uint32_t t979 = GM_LD(uint32_t, (((uint8_t *)t978) + 12));
                                                                uint64_t t980 = (uint64_t)t979;
                                                                void * t981 = gm_f_bc_at_91tc4br(t977, t980);
                                                                F.l9 = t981;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb54:;
                                                        {
                                                            uint8_t t982 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t983 = (uint8_t)(t982 == ((uint8_t)47ULL));
                                                            if (!t983) {
                                                                goto gm_lb55;
                                                            }
                                                            void * t984 = F.l6;
                                                            void * t985 = F.l12;
                                                            uint32_t t986 = GM_LD(uint32_t, (((uint8_t *)t985) + 4));
                                                            uint64_t t987 = GM_LD(uint64_t, (((uint8_t *)t984) + (uintptr_t)t986 * 8));
                                                            void * t988 = F.l12;
                                                            uint16_t t989 = GM_LD(uint16_t, (((uint8_t *)t988) + 2));
                                                            uint32_t t990 = (uint32_t)t989;
                                                            int64_t t991 = gm_f_sext_g6f00aa(t987, t990);
                                                            void * t992 = F.l6;
                                                            void * t993 = F.l12;
                                                            uint32_t t994 = GM_LD(uint32_t, (((uint8_t *)t993) + 8));
                                                            uint64_t t995 = GM_LD(uint64_t, (((uint8_t *)t992) + (uintptr_t)t994 * 8));
                                                            void * t996 = F.l12;
                                                            uint16_t t997 = GM_LD(uint16_t, (((uint8_t *)t996) + 2));
                                                            uint32_t t998 = (uint32_t)t997;
                                                            int64_t t999 = gm_f_sext_g6f00aa(t995, t998);
                                                            uint8_t t1000 = (t991 < t999);
                                                            uint8_t t1001 = (uint8_t)!t1000;
                                                            if (t1001) {
                                                                void * t1002 = F.l7;
                                                                void * t1003 = F.l12;
                                                                uint32_t t1004 = GM_LD(uint32_t, (((uint8_t *)t1003) + 12));
                                                                uint64_t t1005 = (uint64_t)t1004;
                                                                void * t1006 = gm_f_bc_at_91tc4br(t1002, t1005);
                                                                F.l9 = t1006;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb55:;
                                                        {
                                                            uint8_t t1007 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1008 = (uint8_t)(t1007 == ((uint8_t)48ULL));
                                                            if (!t1008) {
                                                                goto gm_lb56;
                                                            }
                                                            void * t1009 = F.l6;
                                                            void * t1010 = F.l12;
                                                            uint32_t t1011 = GM_LD(uint32_t, (((uint8_t *)t1010) + 4));
                                                            uint64_t t1012 = GM_LD(uint64_t, (((uint8_t *)t1009) + (uintptr_t)t1011 * 8));
                                                            void * t1013 = F.l12;
                                                            uint16_t t1014 = GM_LD(uint16_t, (((uint8_t *)t1013) + 2));
                                                            uint32_t t1015 = (uint32_t)t1014;
                                                            int64_t t1016 = gm_f_sext_g6f00aa(t1012, t1015);
                                                            void * t1017 = F.l6;
                                                            void * t1018 = F.l12;
                                                            uint32_t t1019 = GM_LD(uint32_t, (((uint8_t *)t1018) + 8));
                                                            uint64_t t1020 = GM_LD(uint64_t, (((uint8_t *)t1017) + (uintptr_t)t1019 * 8));
                                                            void * t1021 = F.l12;
                                                            uint16_t t1022 = GM_LD(uint16_t, (((uint8_t *)t1021) + 2));
                                                            uint32_t t1023 = (uint32_t)t1022;
                                                            int64_t t1024 = gm_f_sext_g6f00aa(t1020, t1023);
                                                            uint8_t t1025 = (t1016 <= t1024);
                                                            uint8_t t1026 = (uint8_t)!t1025;
                                                            if (t1026) {
                                                                void * t1027 = F.l7;
                                                                void * t1028 = F.l12;
                                                                uint32_t t1029 = GM_LD(uint32_t, (((uint8_t *)t1028) + 12));
                                                                uint64_t t1030 = (uint64_t)t1029;
                                                                void * t1031 = gm_f_bc_at_91tc4br(t1027, t1030);
                                                                F.l9 = t1031;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb56:;
                                                        {
                                                            uint8_t t1032 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1033 = (uint8_t)(t1032 == ((uint8_t)49ULL));
                                                            if (!t1033) {
                                                                goto gm_lb57;
                                                            }
                                                            void * t1034 = F.l6;
                                                            void * t1035 = F.l12;
                                                            uint32_t t1036 = GM_LD(uint32_t, (((uint8_t *)t1035) + 4));
                                                            uint64_t t1037 = GM_LD(uint64_t, (((uint8_t *)t1034) + (uintptr_t)t1036 * 8));
                                                            double t1038;
                                                            memset(&t1038, 0, sizeof t1038); memcpy(&t1038, ((uint8_t *)&t1037), sizeof t1038 < 8 ? sizeof t1038 : 8);
                                                            void * t1039 = F.l6;
                                                            void * t1040 = F.l12;
                                                            uint32_t t1041 = GM_LD(uint32_t, (((uint8_t *)t1040) + 8));
                                                            uint64_t t1042 = GM_LD(uint64_t, (((uint8_t *)t1039) + (uintptr_t)t1041 * 8));
                                                            double t1043;
                                                            memset(&t1043, 0, sizeof t1043); memcpy(&t1043, ((uint8_t *)&t1042), sizeof t1043 < 8 ? sizeof t1043 : 8);
                                                            uint8_t t1044 = (t1038 < t1043);
                                                            uint8_t t1045 = (uint8_t)!t1044;
                                                            if (t1045) {
                                                                void * t1046 = F.l7;
                                                                void * t1047 = F.l12;
                                                                uint32_t t1048 = GM_LD(uint32_t, (((uint8_t *)t1047) + 12));
                                                                uint64_t t1049 = (uint64_t)t1048;
                                                                void * t1050 = gm_f_bc_at_91tc4br(t1046, t1049);
                                                                F.l9 = t1050;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb57:;
                                                        {
                                                            uint8_t t1051 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1052 = (uint8_t)(t1051 == ((uint8_t)50ULL));
                                                            if (!t1052) {
                                                                goto gm_lb58;
                                                            }
                                                            void * t1053 = F.l6;
                                                            void * t1054 = F.l12;
                                                            uint32_t t1055 = GM_LD(uint32_t, (((uint8_t *)t1054) + 4));
                                                            uint64_t t1056 = GM_LD(uint64_t, (((uint8_t *)t1053) + (uintptr_t)t1055 * 8));
                                                            double t1057;
                                                            memset(&t1057, 0, sizeof t1057); memcpy(&t1057, ((uint8_t *)&t1056), sizeof t1057 < 8 ? sizeof t1057 : 8);
                                                            void * t1058 = F.l6;
                                                            void * t1059 = F.l12;
                                                            uint32_t t1060 = GM_LD(uint32_t, (((uint8_t *)t1059) + 8));
                                                            uint64_t t1061 = GM_LD(uint64_t, (((uint8_t *)t1058) + (uintptr_t)t1060 * 8));
                                                            double t1062;
                                                            memset(&t1062, 0, sizeof t1062); memcpy(&t1062, ((uint8_t *)&t1061), sizeof t1062 < 8 ? sizeof t1062 : 8);
                                                            uint8_t t1063 = (t1057 <= t1062);
                                                            uint8_t t1064 = (uint8_t)!t1063;
                                                            if (t1064) {
                                                                void * t1065 = F.l7;
                                                                void * t1066 = F.l12;
                                                                uint32_t t1067 = GM_LD(uint32_t, (((uint8_t *)t1066) + 12));
                                                                uint64_t t1068 = (uint64_t)t1067;
                                                                void * t1069 = gm_f_bc_at_91tc4br(t1065, t1068);
                                                                F.l9 = t1069;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb58:;
                                                        {
                                                            uint8_t t1070 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1071 = (uint8_t)(t1070 == ((uint8_t)51ULL));
                                                            if (!t1071) {
                                                                goto gm_lb59;
                                                            }
                                                            void * t1072 = F.l6;
                                                            void * t1073 = F.l12;
                                                            uint32_t t1074 = GM_LD(uint32_t, (((uint8_t *)t1073) + 4));
                                                            uint64_t t1075 = GM_LD(uint64_t, (((uint8_t *)t1072) + (uintptr_t)t1074 * 8));
                                                            void * t1076 = F.l6;
                                                            void * t1077 = F.l12;
                                                            uint32_t t1078 = GM_LD(uint32_t, (((uint8_t *)t1077) + 8));
                                                            uint64_t t1079 = GM_LD(uint64_t, (((uint8_t *)t1076) + (uintptr_t)t1078 * 8));
                                                            uint8_t t1080 = ((t1075 == t1079));
                                                            if (t1080) {
                                                                void * t1081 = F.l7;
                                                                void * t1082 = F.l12;
                                                                uint32_t t1083 = GM_LD(uint32_t, (((uint8_t *)t1082) + 12));
                                                                uint64_t t1084 = (uint64_t)t1083;
                                                                void * t1085 = gm_f_bc_at_91tc4br(t1081, t1084);
                                                                F.l9 = t1085;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb59:;
                                                        {
                                                            uint8_t t1086 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1087 = (uint8_t)(t1086 == ((uint8_t)52ULL));
                                                            if (!t1087) {
                                                                goto gm_lb60;
                                                            }
                                                            void * t1088 = F.l6;
                                                            void * t1089 = F.l12;
                                                            uint32_t t1090 = GM_LD(uint32_t, (((uint8_t *)t1089) + 4));
                                                            uint64_t t1091 = GM_LD(uint64_t, (((uint8_t *)t1088) + (uintptr_t)t1090 * 8));
                                                            void * t1092 = F.l6;
                                                            void * t1093 = F.l12;
                                                            uint32_t t1094 = GM_LD(uint32_t, (((uint8_t *)t1093) + 8));
                                                            uint64_t t1095 = GM_LD(uint64_t, (((uint8_t *)t1092) + (uintptr_t)t1094 * 8));
                                                            uint8_t t1096 = (!(t1091 == t1095));
                                                            if (t1096) {
                                                                void * t1097 = F.l7;
                                                                void * t1098 = F.l12;
                                                                uint32_t t1099 = GM_LD(uint32_t, (((uint8_t *)t1098) + 12));
                                                                uint64_t t1100 = (uint64_t)t1099;
                                                                void * t1101 = gm_f_bc_at_91tc4br(t1097, t1100);
                                                                F.l9 = t1101;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb60:;
                                                        {
                                                            uint8_t t1102 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1103 = (uint8_t)(t1102 == ((uint8_t)53ULL));
                                                            if (!t1103) {
                                                                goto gm_lb61;
                                                            }
                                                            void * t1104 = F.l7;
                                                            void * t1105 = F.l12;
                                                            uint32_t t1106 = GM_LD(uint32_t, (((uint8_t *)t1105) + 4));
                                                            uint64_t t1107 = (uint64_t)t1106;
                                                            void * t1108 = gm_f_bc_at_91tc4br(t1104, t1107);
                                                            F.l9 = t1108;
                                                            goto gm_lb8;
                                                        }
gm_lb61:;
                                                        {
                                                            uint8_t t1109 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1110 = (uint8_t)(t1109 == ((uint8_t)54ULL));
                                                            if (!t1110) {
                                                                goto gm_lb62;
                                                            }
                                                            void * t1111 = F.l6;
                                                            void * t1112 = F.l12;
                                                            uint32_t t1113 = GM_LD(uint32_t, (((uint8_t *)t1112) + 4));
                                                            uint64_t t1114 = GM_LD(uint64_t, (((uint8_t *)t1111) + (uintptr_t)t1113 * 8));
                                                            uint8_t t1115 = ((t1114 == ((uint64_t)0ULL)));
                                                            if (t1115) {
                                                                void * t1116 = F.l7;
                                                                void * t1117 = F.l12;
                                                                uint32_t t1118 = GM_LD(uint32_t, (((uint8_t *)t1117) + 12));
                                                                uint64_t t1119 = (uint64_t)t1118;
                                                                void * t1120 = gm_f_bc_at_91tc4br(t1116, t1119);
                                                                F.l9 = t1120;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb62:;
                                                        {
                                                            uint8_t t1121 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1122 = (uint8_t)(t1121 == ((uint8_t)55ULL));
                                                            if (!t1122) {
                                                                goto gm_lb63;
                                                            }
                                                            void * t1123 = F.l6;
                                                            void * t1124 = F.l12;
                                                            uint32_t t1125 = GM_LD(uint32_t, (((uint8_t *)t1124) + 4));
                                                            uint64_t t1126 = GM_LD(uint64_t, (((uint8_t *)t1123) + (uintptr_t)t1125 * 8));
                                                            uint8_t t1127 = (!(t1126 == ((uint64_t)0ULL)));
                                                            if (t1127) {
                                                                void * t1128 = F.l7;
                                                                void * t1129 = F.l12;
                                                                uint32_t t1130 = GM_LD(uint32_t, (((uint8_t *)t1129) + 12));
                                                                uint64_t t1131 = (uint64_t)t1130;
                                                                void * t1132 = gm_f_bc_at_91tc4br(t1128, t1131);
                                                                F.l9 = t1132;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb63:;
                                                        {
                                                            uint8_t t1133 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1134 = (uint8_t)(t1133 == ((uint8_t)56ULL));
                                                            if (!t1134) {
                                                                goto gm_lb64;
                                                            }
                                                            void * t1135 = F.l0;
                                                            uint64_t t1136 = GM_LD(uint64_t, ((((uint8_t *)t1135) + 1600) + 8));
                                                            uint8_t t1137 = (t1136 > ((uint64_t)1ULL));
                                                            if (t1137) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1138 = F.l7;
                                                            void * t1139 = F.l12;
                                                            uint32_t t1140 = GM_LD(uint32_t, (((uint8_t *)t1139) + 4));
                                                            uint64_t t1141 = (uint64_t)t1140;
                                                            void * t1142 = gm_f_bc_at_91tc4br(t1138, t1141);
                                                            F.l9 = t1142;
                                                            goto gm_lb8;
                                                        }
gm_lb64:;
                                                        {
                                                            uint8_t t1143 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1144 = (uint8_t)(t1143 == ((uint8_t)57ULL));
                                                            if (!t1144) {
                                                                goto gm_lb65;
                                                            }
                                                            void * t1145 = F.l6;
                                                            void * t1146 = F.l12;
                                                            uint32_t t1147 = GM_LD(uint32_t, (((uint8_t *)t1146) + 4));
                                                            void * t1148 = F.l6;
                                                            void * t1149 = F.l12;
                                                            uint32_t t1150 = GM_LD(uint32_t, (((uint8_t *)t1149) + 8));
                                                            uint64_t t1151 = (uint64_t)t1150;
                                                            void * t1152 = gm_f_fat_pnqciib(t1148, t1151);
                                                            uint64_t t1153 = gm_f_ld1_adb1ani(t1152);
                                                            GM_ST(uint64_t, (((uint8_t *)t1145) + (uintptr_t)t1147 * 8), t1153);
                                                            goto gm_lb9;
                                                        }
gm_lb65:;
                                                    }
                                                    {
                                                        {
                                                            uint8_t t1154 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1155 = (uint8_t)(t1154 == ((uint8_t)58ULL));
                                                            if (!t1155) {
                                                                goto gm_lb66;
                                                            }
                                                            void * t1156 = F.l6;
                                                            void * t1157 = F.l12;
                                                            uint32_t t1158 = GM_LD(uint32_t, (((uint8_t *)t1157) + 4));
                                                            void * t1159 = F.l6;
                                                            void * t1160 = F.l12;
                                                            uint32_t t1161 = GM_LD(uint32_t, (((uint8_t *)t1160) + 8));
                                                            uint64_t t1162 = (uint64_t)t1161;
                                                            void * t1163 = gm_f_fat_pnqciib(t1159, t1162);
                                                            uint64_t t1164 = gm_f_ld2_gce8h7a(t1163);
                                                            GM_ST(uint64_t, (((uint8_t *)t1156) + (uintptr_t)t1158 * 8), t1164);
                                                            goto gm_lb9;
                                                        }
gm_lb66:;
                                                        {
                                                            uint8_t t1165 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1166 = (uint8_t)(t1165 == ((uint8_t)59ULL));
                                                            if (!t1166) {
                                                                goto gm_lb67;
                                                            }
                                                            void * t1167 = F.l6;
                                                            void * t1168 = F.l12;
                                                            uint32_t t1169 = GM_LD(uint32_t, (((uint8_t *)t1168) + 4));
                                                            void * t1170 = F.l6;
                                                            void * t1171 = F.l12;
                                                            uint32_t t1172 = GM_LD(uint32_t, (((uint8_t *)t1171) + 8));
                                                            uint64_t t1173 = (uint64_t)t1172;
                                                            void * t1174 = gm_f_fat_pnqciib(t1170, t1173);
                                                            uint64_t t1175 = gm_f_ld4_lj8nmpt(t1174);
                                                            GM_ST(uint64_t, (((uint8_t *)t1167) + (uintptr_t)t1169 * 8), t1175);
                                                            goto gm_lb9;
                                                        }
gm_lb67:;
                                                        {
                                                            uint8_t t1176 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1177 = (uint8_t)(t1176 == ((uint8_t)60ULL));
                                                            if (!t1177) {
                                                                goto gm_lb68;
                                                            }
                                                            void * t1178 = F.l6;
                                                            void * t1179 = F.l12;
                                                            uint32_t t1180 = GM_LD(uint32_t, (((uint8_t *)t1179) + 4));
                                                            void * t1181 = F.l6;
                                                            void * t1182 = F.l12;
                                                            uint32_t t1183 = GM_LD(uint32_t, (((uint8_t *)t1182) + 8));
                                                            uint64_t t1184 = (uint64_t)t1183;
                                                            void * t1185 = gm_f_fat_pnqciib(t1181, t1184);
                                                            uint64_t t1186 = gm_f_ld8_ecs41ho(t1185);
                                                            GM_ST(uint64_t, (((uint8_t *)t1178) + (uintptr_t)t1180 * 8), t1186);
                                                            goto gm_lb9;
                                                        }
gm_lb68:;
                                                        {
                                                            uint8_t t1187 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1188 = (uint8_t)(t1187 == ((uint8_t)61ULL));
                                                            if (!t1188) {
                                                                goto gm_lb69;
                                                            }
                                                            void * t1189 = F.l6;
                                                            void * t1190 = F.l12;
                                                            uint32_t t1191 = GM_LD(uint32_t, (((uint8_t *)t1190) + 4));
                                                            uint64_t t1192 = (uint64_t)t1191;
                                                            void * t1193 = gm_f_fat_pnqciib(t1189, t1192);
                                                            void * t1194 = F.l6;
                                                            void * t1195 = F.l12;
                                                            uint32_t t1196 = GM_LD(uint32_t, (((uint8_t *)t1195) + 8));
                                                            uint64_t t1197 = GM_LD(uint64_t, (((uint8_t *)t1194) + (uintptr_t)t1196 * 8));
                                                            gm_f_st1_aqrj474(t1193, t1197);
                                                            goto gm_lb9;
                                                        }
gm_lb69:;
                                                        {
                                                            uint8_t t1198 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1199 = (uint8_t)(t1198 == ((uint8_t)62ULL));
                                                            if (!t1199) {
                                                                goto gm_lb70;
                                                            }
                                                            void * t1200 = F.l6;
                                                            void * t1201 = F.l12;
                                                            uint32_t t1202 = GM_LD(uint32_t, (((uint8_t *)t1201) + 4));
                                                            uint64_t t1203 = (uint64_t)t1202;
                                                            void * t1204 = gm_f_fat_pnqciib(t1200, t1203);
                                                            void * t1205 = F.l6;
                                                            void * t1206 = F.l12;
                                                            uint32_t t1207 = GM_LD(uint32_t, (((uint8_t *)t1206) + 8));
                                                            uint64_t t1208 = GM_LD(uint64_t, (((uint8_t *)t1205) + (uintptr_t)t1207 * 8));
                                                            gm_f_st2_lkdmkcq(t1204, t1208);
                                                            goto gm_lb9;
                                                        }
gm_lb70:;
                                                        {
                                                            uint8_t t1209 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1210 = (uint8_t)(t1209 == ((uint8_t)63ULL));
                                                            if (!t1210) {
                                                                goto gm_lb71;
                                                            }
                                                            void * t1211 = F.l6;
                                                            void * t1212 = F.l12;
                                                            uint32_t t1213 = GM_LD(uint32_t, (((uint8_t *)t1212) + 4));
                                                            uint64_t t1214 = (uint64_t)t1213;
                                                            void * t1215 = gm_f_fat_pnqciib(t1211, t1214);
                                                            void * t1216 = F.l6;
                                                            void * t1217 = F.l12;
                                                            uint32_t t1218 = GM_LD(uint32_t, (((uint8_t *)t1217) + 8));
                                                            uint64_t t1219 = GM_LD(uint64_t, (((uint8_t *)t1216) + (uintptr_t)t1218 * 8));
                                                            gm_f_st4_38u38jn(t1215, t1219);
                                                            goto gm_lb9;
                                                        }
gm_lb71:;
                                                        {
                                                            uint8_t t1220 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1221 = (uint8_t)(t1220 == ((uint8_t)64ULL));
                                                            if (!t1221) {
                                                                goto gm_lb72;
                                                            }
                                                            void * t1222 = F.l6;
                                                            void * t1223 = F.l12;
                                                            uint32_t t1224 = GM_LD(uint32_t, (((uint8_t *)t1223) + 4));
                                                            uint64_t t1225 = (uint64_t)t1224;
                                                            void * t1226 = gm_f_fat_pnqciib(t1222, t1225);
                                                            void * t1227 = F.l6;
                                                            void * t1228 = F.l12;
                                                            uint32_t t1229 = GM_LD(uint32_t, (((uint8_t *)t1228) + 8));
                                                            uint64_t t1230 = GM_LD(uint64_t, (((uint8_t *)t1227) + (uintptr_t)t1229 * 8));
                                                            gm_f_st8_6aops52(t1226, t1230);
                                                            goto gm_lb9;
                                                        }
gm_lb72:;
                                                        {
                                                            uint8_t t1231 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1232 = (uint8_t)(t1231 == ((uint8_t)65ULL));
                                                            if (!t1232) {
                                                                goto gm_lb73;
                                                            }
                                                            void * t1233 = F.l6;
                                                            void * t1234 = F.l12;
                                                            uint32_t t1235 = GM_LD(uint32_t, (((uint8_t *)t1234) + 4));
                                                            void * t1236 = F.l6;
                                                            void * t1237 = F.l12;
                                                            uint32_t t1238 = GM_LD(uint32_t, (((uint8_t *)t1237) + 8));
                                                            uint64_t t1239 = (uint64_t)t1238;
                                                            void * t1240 = F.l6;
                                                            void * t1241 = F.l12;
                                                            uint32_t t1242 = GM_LD(uint32_t, (((uint8_t *)t1241) + 12));
                                                            uint64_t t1243 = GM_LD(uint64_t, (((uint8_t *)t1240) + (uintptr_t)t1242 * 8));
                                                            uint64_t t1244 = gm_f_us_cuv01fp(t1243);
                                                            uint64_t r1245; bool o1246 = __builtin_add_overflow(t1239, t1244, &r1245);
                                                            if (o1246) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 409, 53);
                                                            uint64_t t1247 = r1245;
                                                            void * t1248 = gm_f_fat_pnqciib(t1236, t1247);
                                                            void * t1249 = F.l12;
                                                            uint8_t t1250 = GM_LD(uint8_t, (((uint8_t *)t1249) + 1));
                                                            uint64_t t1251 = gm_f_ldn_94iknnm(t1248, t1250);
                                                            GM_ST(uint64_t, (((uint8_t *)t1233) + (uintptr_t)t1235 * 8), t1251);
                                                            goto gm_lb9;
                                                        }
gm_lb73:;
                                                        {
                                                            uint8_t t1252 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1253 = (uint8_t)(t1252 == ((uint8_t)66ULL));
                                                            if (!t1253) {
                                                                goto gm_lb74;
                                                            }
                                                            void * t1254 = F.l6;
                                                            void * t1255 = F.l12;
                                                            uint32_t t1256 = GM_LD(uint32_t, (((uint8_t *)t1255) + 4));
                                                            uint64_t t1257 = (uint64_t)t1256;
                                                            void * t1258 = F.l6;
                                                            void * t1259 = F.l12;
                                                            uint32_t t1260 = GM_LD(uint32_t, (((uint8_t *)t1259) + 8));
                                                            uint64_t t1261 = GM_LD(uint64_t, (((uint8_t *)t1258) + (uintptr_t)t1260 * 8));
                                                            uint64_t t1262 = gm_f_us_cuv01fp(t1261);
                                                            uint64_t r1263; bool o1264 = __builtin_add_overflow(t1257, t1262, &r1263);
                                                            if (o1264) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 410, 42);
                                                            uint64_t t1265 = r1263;
                                                            void * t1266 = gm_f_fat_pnqciib(t1254, t1265);
                                                            void * t1267 = F.l12;
                                                            uint8_t t1268 = GM_LD(uint8_t, (((uint8_t *)t1267) + 1));
                                                            void * t1269 = F.l6;
                                                            void * t1270 = F.l12;
                                                            uint32_t t1271 = GM_LD(uint32_t, (((uint8_t *)t1270) + 12));
                                                            uint64_t t1272 = GM_LD(uint64_t, (((uint8_t *)t1269) + (uintptr_t)t1271 * 8));
                                                            gm_f_stn_cbrtno6(t1266, t1268, t1272);
                                                            goto gm_lb9;
                                                        }
gm_lb74:;
                                                        {
                                                            uint8_t t1273 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1274 = (uint8_t)(t1273 == ((uint8_t)67ULL));
                                                            if (!t1274) {
                                                                goto gm_lb75;
                                                            }
                                                            void * t1275 = F.l0;
                                                            void * t1276 = (void *)(((uint8_t *)t1275) + 112);
                                                            void * t1277 = F.l6;
                                                            void * t1278 = F.l12;
                                                            uint32_t t1279 = GM_LD(uint32_t, (((uint8_t *)t1278) + 8));
                                                            uint64_t t1280 = GM_LD(uint64_t, (((uint8_t *)t1277) + (uintptr_t)t1279 * 8));
                                                            void * t1281 = F.l12;
                                                            uint32_t t1282 = GM_LD(uint32_t, (((uint8_t *)t1281) + 12));
                                                            uint64_t t1283 = (uint64_t)t1282;
                                                            uint64_t t1284 = (uint64_t)((uint64_t)t1280 + (uint64_t)t1283);
                                                            void * t1285 = gm_f_view_qalkbv1(t1276, t1284, ((uint64_t)1ULL), ((uint8_t)0));
                                                            F.l94 = t1285;
                                                            uint8_t t1286 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l94)) != 0);
                                                            if (t1286) {
                                                                void * t1287 = GM_LD(void *, ((uint8_t *)&F.l94));
                                                                F.l17 = t1287;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1288 = F.l6;
                                                            void * t1289 = F.l12;
                                                            uint32_t t1290 = GM_LD(uint32_t, (((uint8_t *)t1289) + 4));
                                                            void * t1291 = F.l17;
                                                            uint64_t t1292 = gm_f_ld1_adb1ani(t1291);
                                                            GM_ST(uint64_t, (((uint8_t *)t1288) + (uintptr_t)t1290 * 8), t1292);
                                                            goto gm_lb9;
                                                        }
gm_lb75:;
                                                        {
                                                            uint8_t t1293 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1294 = (uint8_t)(t1293 == ((uint8_t)68ULL));
                                                            if (!t1294) {
                                                                goto gm_lb76;
                                                            }
                                                            void * t1295 = F.l0;
                                                            void * t1296 = F.l6;
                                                            void * t1297 = F.l12;
                                                            uint32_t t1298 = GM_LD(uint32_t, (((uint8_t *)t1297) + 8));
                                                            uint64_t t1299 = GM_LD(uint64_t, (((uint8_t *)t1296) + (uintptr_t)t1298 * 8));
                                                            void * t1300 = F.l12;
                                                            uint32_t t1301 = GM_LD(uint32_t, (((uint8_t *)t1300) + 12));
                                                            uint64_t t1302 = (uint64_t)t1301;
                                                            uint64_t t1303 = (uint64_t)((uint64_t)t1299 + (uint64_t)t1302);
                                                            void * t1304 = F.l12;
                                                            uint16_t t1305 = GM_LD(uint16_t, (((uint8_t *)t1304) + 2));
                                                            uint64_t t1306 = (uint64_t)t1305;
                                                            void * t1307 = gm_f_vm_view_fo2var1(t1295, t1303, ((uint64_t)2ULL), t1306, ((uint8_t)0));
                                                            F.l95 = t1307;
                                                            uint8_t t1308 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l95)) != 0);
                                                            if (t1308) {
                                                                void * t1309 = GM_LD(void *, ((uint8_t *)&F.l95));
                                                                F.l18 = t1309;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1310 = F.l6;
                                                            void * t1311 = F.l12;
                                                            uint32_t t1312 = GM_LD(uint32_t, (((uint8_t *)t1311) + 4));
                                                            void * t1313 = F.l18;
                                                            uint64_t t1314 = gm_f_ld2_gce8h7a(t1313);
                                                            GM_ST(uint64_t, (((uint8_t *)t1310) + (uintptr_t)t1312 * 8), t1314);
                                                            goto gm_lb9;
                                                        }
gm_lb76:;
                                                        {
                                                            uint8_t t1315 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1316 = (uint8_t)(t1315 == ((uint8_t)69ULL));
                                                            if (!t1316) {
                                                                goto gm_lb77;
                                                            }
                                                            void * t1317 = F.l0;
                                                            void * t1318 = F.l6;
                                                            void * t1319 = F.l12;
                                                            uint32_t t1320 = GM_LD(uint32_t, (((uint8_t *)t1319) + 8));
                                                            uint64_t t1321 = GM_LD(uint64_t, (((uint8_t *)t1318) + (uintptr_t)t1320 * 8));
                                                            void * t1322 = F.l12;
                                                            uint32_t t1323 = GM_LD(uint32_t, (((uint8_t *)t1322) + 12));
                                                            uint64_t t1324 = (uint64_t)t1323;
                                                            uint64_t t1325 = (uint64_t)((uint64_t)t1321 + (uint64_t)t1324);
                                                            void * t1326 = F.l12;
                                                            uint16_t t1327 = GM_LD(uint16_t, (((uint8_t *)t1326) + 2));
                                                            uint64_t t1328 = (uint64_t)t1327;
                                                            void * t1329 = gm_f_vm_view_fo2var1(t1317, t1325, ((uint64_t)4ULL), t1328, ((uint8_t)0));
                                                            F.l96 = t1329;
                                                            uint8_t t1330 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l96)) != 0);
                                                            if (t1330) {
                                                                void * t1331 = GM_LD(void *, ((uint8_t *)&F.l96));
                                                                F.l19 = t1331;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1332 = F.l6;
                                                            void * t1333 = F.l12;
                                                            uint32_t t1334 = GM_LD(uint32_t, (((uint8_t *)t1333) + 4));
                                                            void * t1335 = F.l19;
                                                            uint64_t t1336 = gm_f_ld4_lj8nmpt(t1335);
                                                            GM_ST(uint64_t, (((uint8_t *)t1332) + (uintptr_t)t1334 * 8), t1336);
                                                            goto gm_lb9;
                                                        }
gm_lb77:;
                                                        {
                                                            uint8_t t1337 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1338 = (uint8_t)(t1337 == ((uint8_t)70ULL));
                                                            if (!t1338) {
                                                                goto gm_lb78;
                                                            }
                                                            void * t1339 = F.l0;
                                                            void * t1340 = F.l6;
                                                            void * t1341 = F.l12;
                                                            uint32_t t1342 = GM_LD(uint32_t, (((uint8_t *)t1341) + 8));
                                                            uint64_t t1343 = GM_LD(uint64_t, (((uint8_t *)t1340) + (uintptr_t)t1342 * 8));
                                                            void * t1344 = F.l12;
                                                            uint32_t t1345 = GM_LD(uint32_t, (((uint8_t *)t1344) + 12));
                                                            uint64_t t1346 = (uint64_t)t1345;
                                                            uint64_t t1347 = (uint64_t)((uint64_t)t1343 + (uint64_t)t1346);
                                                            void * t1348 = F.l12;
                                                            uint16_t t1349 = GM_LD(uint16_t, (((uint8_t *)t1348) + 2));
                                                            uint64_t t1350 = (uint64_t)t1349;
                                                            void * t1351 = gm_f_vm_view_fo2var1(t1339, t1347, ((uint64_t)8ULL), t1350, ((uint8_t)0));
                                                            F.l97 = t1351;
                                                            uint8_t t1352 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l97)) != 0);
                                                            if (t1352) {
                                                                void * t1353 = GM_LD(void *, ((uint8_t *)&F.l97));
                                                                F.l20 = t1353;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1354 = F.l6;
                                                            void * t1355 = F.l12;
                                                            uint32_t t1356 = GM_LD(uint32_t, (((uint8_t *)t1355) + 4));
                                                            void * t1357 = F.l20;
                                                            uint64_t t1358 = gm_f_ld8_ecs41ho(t1357);
                                                            GM_ST(uint64_t, (((uint8_t *)t1354) + (uintptr_t)t1356 * 8), t1358);
                                                            goto gm_lb9;
                                                        }
gm_lb78:;
                                                        {
                                                            uint8_t t1359 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1360 = (uint8_t)(t1359 == ((uint8_t)71ULL));
                                                            if (!t1360) {
                                                                goto gm_lb79;
                                                            }
                                                            void * t1361 = F.l0;
                                                            void * t1362 = (void *)(((uint8_t *)t1361) + 112);
                                                            void * t1363 = F.l6;
                                                            void * t1364 = F.l12;
                                                            uint32_t t1365 = GM_LD(uint32_t, (((uint8_t *)t1364) + 4));
                                                            uint64_t t1366 = GM_LD(uint64_t, (((uint8_t *)t1363) + (uintptr_t)t1365 * 8));
                                                            void * t1367 = F.l12;
                                                            uint32_t t1368 = GM_LD(uint32_t, (((uint8_t *)t1367) + 12));
                                                            uint64_t t1369 = (uint64_t)t1368;
                                                            uint64_t t1370 = (uint64_t)((uint64_t)t1366 + (uint64_t)t1369);
                                                            void * t1371 = gm_f_view_qalkbv1(t1362, t1370, ((uint64_t)1ULL), ((uint8_t)1));
                                                            F.l98 = t1371;
                                                            uint8_t t1372 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l98)) != 0);
                                                            if (t1372) {
                                                                void * t1373 = GM_LD(void *, ((uint8_t *)&F.l98));
                                                                F.l21 = t1373;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1374 = F.l21;
                                                            void * t1375 = F.l6;
                                                            void * t1376 = F.l12;
                                                            uint32_t t1377 = GM_LD(uint32_t, (((uint8_t *)t1376) + 8));
                                                            uint64_t t1378 = GM_LD(uint64_t, (((uint8_t *)t1375) + (uintptr_t)t1377 * 8));
                                                            gm_f_st1_aqrj474(t1374, t1378);
                                                            goto gm_lb9;
                                                        }
gm_lb79:;
                                                        {
                                                            uint8_t t1379 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1380 = (uint8_t)(t1379 == ((uint8_t)72ULL));
                                                            if (!t1380) {
                                                                goto gm_lb80;
                                                            }
                                                            void * t1381 = F.l0;
                                                            void * t1382 = F.l6;
                                                            void * t1383 = F.l12;
                                                            uint32_t t1384 = GM_LD(uint32_t, (((uint8_t *)t1383) + 4));
                                                            uint64_t t1385 = GM_LD(uint64_t, (((uint8_t *)t1382) + (uintptr_t)t1384 * 8));
                                                            void * t1386 = F.l12;
                                                            uint32_t t1387 = GM_LD(uint32_t, (((uint8_t *)t1386) + 12));
                                                            uint64_t t1388 = (uint64_t)t1387;
                                                            uint64_t t1389 = (uint64_t)((uint64_t)t1385 + (uint64_t)t1388);
                                                            void * t1390 = F.l12;
                                                            uint16_t t1391 = GM_LD(uint16_t, (((uint8_t *)t1390) + 2));
                                                            uint64_t t1392 = (uint64_t)t1391;
                                                            void * t1393 = gm_f_vm_view_fo2var1(t1381, t1389, ((uint64_t)2ULL), t1392, ((uint8_t)1));
                                                            F.l99 = t1393;
                                                            uint8_t t1394 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l99)) != 0);
                                                            if (t1394) {
                                                                void * t1395 = GM_LD(void *, ((uint8_t *)&F.l99));
                                                                F.l22 = t1395;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1396 = F.l22;
                                                            void * t1397 = F.l6;
                                                            void * t1398 = F.l12;
                                                            uint32_t t1399 = GM_LD(uint32_t, (((uint8_t *)t1398) + 8));
                                                            uint64_t t1400 = GM_LD(uint64_t, (((uint8_t *)t1397) + (uintptr_t)t1399 * 8));
                                                            gm_f_st2_lkdmkcq(t1396, t1400);
                                                            goto gm_lb9;
                                                        }
gm_lb80:;
                                                        {
                                                            uint8_t t1401 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1402 = (uint8_t)(t1401 == ((uint8_t)73ULL));
                                                            if (!t1402) {
                                                                goto gm_lb81;
                                                            }
                                                            void * t1403 = F.l0;
                                                            void * t1404 = F.l6;
                                                            void * t1405 = F.l12;
                                                            uint32_t t1406 = GM_LD(uint32_t, (((uint8_t *)t1405) + 4));
                                                            uint64_t t1407 = GM_LD(uint64_t, (((uint8_t *)t1404) + (uintptr_t)t1406 * 8));
                                                            void * t1408 = F.l12;
                                                            uint32_t t1409 = GM_LD(uint32_t, (((uint8_t *)t1408) + 12));
                                                            uint64_t t1410 = (uint64_t)t1409;
                                                            uint64_t t1411 = (uint64_t)((uint64_t)t1407 + (uint64_t)t1410);
                                                            void * t1412 = F.l12;
                                                            uint16_t t1413 = GM_LD(uint16_t, (((uint8_t *)t1412) + 2));
                                                            uint64_t t1414 = (uint64_t)t1413;
                                                            void * t1415 = gm_f_vm_view_fo2var1(t1403, t1411, ((uint64_t)4ULL), t1414, ((uint8_t)1));
                                                            F.l100 = t1415;
                                                            uint8_t t1416 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l100)) != 0);
                                                            if (t1416) {
                                                                void * t1417 = GM_LD(void *, ((uint8_t *)&F.l100));
                                                                F.l23 = t1417;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1418 = F.l23;
                                                            void * t1419 = F.l6;
                                                            void * t1420 = F.l12;
                                                            uint32_t t1421 = GM_LD(uint32_t, (((uint8_t *)t1420) + 8));
                                                            uint64_t t1422 = GM_LD(uint64_t, (((uint8_t *)t1419) + (uintptr_t)t1421 * 8));
                                                            gm_f_st4_38u38jn(t1418, t1422);
                                                            goto gm_lb9;
                                                        }
gm_lb81:;
                                                        {
                                                            uint8_t t1423 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1424 = (uint8_t)(t1423 == ((uint8_t)74ULL));
                                                            if (!t1424) {
                                                                goto gm_lb82;
                                                            }
                                                            void * t1425 = F.l0;
                                                            void * t1426 = F.l6;
                                                            void * t1427 = F.l12;
                                                            uint32_t t1428 = GM_LD(uint32_t, (((uint8_t *)t1427) + 4));
                                                            uint64_t t1429 = GM_LD(uint64_t, (((uint8_t *)t1426) + (uintptr_t)t1428 * 8));
                                                            void * t1430 = F.l12;
                                                            uint32_t t1431 = GM_LD(uint32_t, (((uint8_t *)t1430) + 12));
                                                            uint64_t t1432 = (uint64_t)t1431;
                                                            uint64_t t1433 = (uint64_t)((uint64_t)t1429 + (uint64_t)t1432);
                                                            void * t1434 = F.l12;
                                                            uint16_t t1435 = GM_LD(uint16_t, (((uint8_t *)t1434) + 2));
                                                            uint64_t t1436 = (uint64_t)t1435;
                                                            void * t1437 = gm_f_vm_view_fo2var1(t1425, t1433, ((uint64_t)8ULL), t1436, ((uint8_t)1));
                                                            F.l101 = t1437;
                                                            uint8_t t1438 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l101)) != 0);
                                                            if (t1438) {
                                                                void * t1439 = GM_LD(void *, ((uint8_t *)&F.l101));
                                                                F.l24 = t1439;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1440 = F.l24;
                                                            void * t1441 = F.l6;
                                                            void * t1442 = F.l12;
                                                            uint32_t t1443 = GM_LD(uint32_t, (((uint8_t *)t1442) + 8));
                                                            uint64_t t1444 = GM_LD(uint64_t, (((uint8_t *)t1441) + (uintptr_t)t1443 * 8));
                                                            gm_f_st8_6aops52(t1440, t1444);
                                                            goto gm_lb9;
                                                        }
gm_lb82:;
                                                        {
                                                            {
                                                                {
                                                                    uint8_t t1445 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t1446 = (uint8_t)(t1445 == ((uint8_t)75ULL));
                                                                    if (!t1446) {
                                                                        goto gm_lb85;
                                                                    }
                                                                    goto gm_lb84;
                                                                }
gm_lb85:;
                                                                {
                                                                    uint8_t t1447 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t1448 = (uint8_t)(t1447 == ((uint8_t)77ULL));
                                                                    if (!t1448) {
                                                                        goto gm_lb86;
                                                                    }
                                                                    goto gm_lb84;
                                                                }
gm_lb86:;
                                                                goto gm_lb83;
                                                            }
gm_lb84:;
                                                            void * t1449 = F.l6;
                                                            void * t1450 = F.l12;
                                                            uint32_t t1451 = GM_LD(uint32_t, (((uint8_t *)t1450) + 12));
                                                            uint64_t t1452 = GM_LD(uint64_t, (((uint8_t *)t1449) + (uintptr_t)t1451 * 8));
                                                            F.l25 = t1452;
                                                            {
                                                                {
                                                                    void * t1453 = F.l12;
                                                                    gm_t9qkh0rsooc8d t1454 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t1453));
                                                                    uint8_t t1455 = GM_LD(uint8_t, (((uint8_t *)&t1454) + 0));
                                                                    uint8_t t1456 = (uint8_t)((t1455 == ((uint8_t)75ULL)));
                                                                    if (!t1456) {
                                                                        goto gm_lb88;
                                                                    }
                                                                    uint64_t t1457 = F.l25;
                                                                    void * t1458 = F.l6;
                                                                    void * t1459 = F.l12;
                                                                    uint32_t t1460 = GM_LD(uint32_t, (((uint8_t *)t1459) + 8));
                                                                    uint64_t t1461 = (uint64_t)t1460;
                                                                    uint64_t r1462; bool o1463 = __builtin_add_overflow(t1461, ((uint64_t)1ULL), &r1462);
                                                                    if (o1463) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 445, 55);
                                                                    uint64_t t1464 = r1462;
                                                                    uint64_t t1465 = GM_LD(uint64_t, (((uint8_t *)t1458) + (uintptr_t)t1464 * 8));
                                                                    uint8_t t1466 = (t1457 >= t1465);
                                                                    if (!t1466) {
                                                                        goto gm_lb88;
                                                                    }
                                                                    goto gm_lb6;
                                                                }
gm_lb88:;
                                                            }
gm_lb87:;
                                                            void * t1467 = F.l0;
                                                            void * t1468 = F.l6;
                                                            void * t1469 = F.l12;
                                                            uint32_t t1470 = GM_LD(uint32_t, (((uint8_t *)t1469) + 8));
                                                            uint64_t t1471 = GM_LD(uint64_t, (((uint8_t *)t1468) + (uintptr_t)t1470 * 8));
                                                            uint64_t t1472 = F.l25;
                                                            void * t1473 = F.l12;
                                                            uint16_t t1474 = GM_LD(uint16_t, (((uint8_t *)t1473) + 2));
                                                            uint64_t t1475 = (uint64_t)t1474;
                                                            uint64_t t1476 = (uint64_t)((uint64_t)t1472 * (uint64_t)t1475);
                                                            uint64_t t1477 = (uint64_t)((uint64_t)t1471 + (uint64_t)t1476);
                                                            void * t1478 = F.l12;
                                                            uint8_t t1479 = GM_LD(uint8_t, (((uint8_t *)t1478) + 1));
                                                            uint64_t t1480 = (uint64_t)t1479;
                                                            void * t1481 = F.l12;
                                                            uint8_t t1482 = GM_LD(uint8_t, (((uint8_t *)t1481) + 1));
                                                            uint64_t t1483 = (uint64_t)t1482;
                                                            void * t1484 = gm_f_vm_view_fo2var1(t1467, t1477, t1480, t1483, ((uint8_t)0));
                                                            F.l102 = t1484;
                                                            uint8_t t1485 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l102)) != 0);
                                                            if (t1485) {
                                                                void * t1486 = GM_LD(void *, ((uint8_t *)&F.l102));
                                                                F.l26 = t1486;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1487 = F.l6;
                                                            void * t1488 = F.l12;
                                                            uint32_t t1489 = GM_LD(uint32_t, (((uint8_t *)t1488) + 4));
                                                            void * t1490 = F.l26;
                                                            void * t1491 = F.l12;
                                                            uint8_t t1492 = GM_LD(uint8_t, (((uint8_t *)t1491) + 1));
                                                            uint64_t t1493 = gm_f_ldn_94iknnm(t1490, t1492);
                                                            GM_ST(uint64_t, (((uint8_t *)t1487) + (uintptr_t)t1489 * 8), t1493);
                                                            goto gm_lb9;
                                                        }
gm_lb83:;
                                                        {
                                                            {
                                                                {
                                                                    uint8_t t1494 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t1495 = (uint8_t)(t1494 == ((uint8_t)76ULL));
                                                                    if (!t1495) {
                                                                        goto gm_lb91;
                                                                    }
                                                                    goto gm_lb90;
                                                                }
gm_lb91:;
                                                                {
                                                                    uint8_t t1496 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t1497 = (uint8_t)(t1496 == ((uint8_t)78ULL));
                                                                    if (!t1497) {
                                                                        goto gm_lb92;
                                                                    }
                                                                    goto gm_lb90;
                                                                }
gm_lb92:;
                                                                goto gm_lb89;
                                                            }
gm_lb90:;
                                                            void * t1498 = F.l6;
                                                            void * t1499 = F.l12;
                                                            uint32_t t1500 = GM_LD(uint32_t, (((uint8_t *)t1499) + 12));
                                                            uint64_t t1501 = GM_LD(uint64_t, (((uint8_t *)t1498) + (uintptr_t)t1500 * 8));
                                                            F.l27 = t1501;
                                                            {
                                                                {
                                                                    void * t1502 = F.l12;
                                                                    gm_t9qkh0rsooc8d t1503 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t1502));
                                                                    uint8_t t1504 = GM_LD(uint8_t, (((uint8_t *)&t1503) + 0));
                                                                    uint8_t t1505 = (uint8_t)((t1504 == ((uint8_t)76ULL)));
                                                                    if (!t1505) {
                                                                        goto gm_lb94;
                                                                    }
                                                                    uint64_t t1506 = F.l27;
                                                                    void * t1507 = F.l6;
                                                                    void * t1508 = F.l12;
                                                                    uint32_t t1509 = GM_LD(uint32_t, (((uint8_t *)t1508) + 4));
                                                                    uint64_t t1510 = (uint64_t)t1509;
                                                                    uint64_t r1511; bool o1512 = __builtin_add_overflow(t1510, ((uint64_t)1ULL), &r1511);
                                                                    if (o1512) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 451, 55);
                                                                    uint64_t t1513 = r1511;
                                                                    uint64_t t1514 = GM_LD(uint64_t, (((uint8_t *)t1507) + (uintptr_t)t1513 * 8));
                                                                    uint8_t t1515 = (t1506 >= t1514);
                                                                    if (!t1515) {
                                                                        goto gm_lb94;
                                                                    }
                                                                    goto gm_lb6;
                                                                }
gm_lb94:;
                                                            }
gm_lb93:;
                                                            void * t1516 = F.l0;
                                                            void * t1517 = F.l6;
                                                            void * t1518 = F.l12;
                                                            uint32_t t1519 = GM_LD(uint32_t, (((uint8_t *)t1518) + 4));
                                                            uint64_t t1520 = GM_LD(uint64_t, (((uint8_t *)t1517) + (uintptr_t)t1519 * 8));
                                                            uint64_t t1521 = F.l27;
                                                            void * t1522 = F.l12;
                                                            uint16_t t1523 = GM_LD(uint16_t, (((uint8_t *)t1522) + 2));
                                                            uint64_t t1524 = (uint64_t)t1523;
                                                            uint64_t t1525 = (uint64_t)((uint64_t)t1521 * (uint64_t)t1524);
                                                            uint64_t t1526 = (uint64_t)((uint64_t)t1520 + (uint64_t)t1525);
                                                            void * t1527 = F.l12;
                                                            uint8_t t1528 = GM_LD(uint8_t, (((uint8_t *)t1527) + 1));
                                                            uint64_t t1529 = (uint64_t)t1528;
                                                            void * t1530 = F.l12;
                                                            uint8_t t1531 = GM_LD(uint8_t, (((uint8_t *)t1530) + 1));
                                                            uint64_t t1532 = (uint64_t)t1531;
                                                            void * t1533 = gm_f_vm_view_fo2var1(t1516, t1526, t1529, t1532, ((uint8_t)1));
                                                            F.l103 = t1533;
                                                            uint8_t t1534 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l103)) != 0);
                                                            if (t1534) {
                                                                void * t1535 = GM_LD(void *, ((uint8_t *)&F.l103));
                                                                F.l28 = t1535;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1536 = F.l28;
                                                            void * t1537 = F.l12;
                                                            uint8_t t1538 = GM_LD(uint8_t, (((uint8_t *)t1537) + 1));
                                                            void * t1539 = F.l6;
                                                            void * t1540 = F.l12;
                                                            uint32_t t1541 = GM_LD(uint32_t, (((uint8_t *)t1540) + 8));
                                                            uint64_t t1542 = GM_LD(uint64_t, (((uint8_t *)t1539) + (uintptr_t)t1541 * 8));
                                                            gm_f_stn_cbrtno6(t1536, t1538, t1542);
                                                            goto gm_lb9;
                                                        }
gm_lb89:;
                                                        {
                                                            uint8_t t1543 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1544 = (uint8_t)(t1543 == ((uint8_t)79ULL));
                                                            if (!t1544) {
                                                                goto gm_lb95;
                                                            }
                                                            void * t1545 = F.l6;
                                                            void * t1546 = F.l12;
                                                            uint32_t t1547 = GM_LD(uint32_t, (((uint8_t *)t1546) + 4));
                                                            void * t1548 = F.l6;
                                                            void * t1549 = F.l12;
                                                            uint32_t t1550 = GM_LD(uint32_t, (((uint8_t *)t1549) + 4));
                                                            uint64_t t1551 = GM_LD(uint64_t, (((uint8_t *)t1548) + (uintptr_t)t1550 * 8));
                                                            void * t1552 = F.l6;
                                                            void * t1553 = F.l12;
                                                            uint32_t t1554 = GM_LD(uint32_t, (((uint8_t *)t1553) + 8));
                                                            uint64_t t1555 = GM_LD(uint64_t, (((uint8_t *)t1552) + (uintptr_t)t1554 * 8));
                                                            void * t1556 = F.l12;
                                                            uint32_t t1557 = GM_LD(uint32_t, (((uint8_t *)t1556) + 12));
                                                            uint64_t t1558 = (uint64_t)t1557;
                                                            uint64_t t1559 = (uint64_t)((uint64_t)t1555 * (uint64_t)t1558);
                                                            uint64_t t1560 = (uint64_t)((uint64_t)t1551 + (uint64_t)t1559);
                                                            GM_ST(uint64_t, (((uint8_t *)t1545) + (uintptr_t)t1547 * 8), t1560);
                                                            goto gm_lb9;
                                                        }
gm_lb95:;
                                                        {
                                                            uint8_t t1561 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1562 = (uint8_t)(t1561 == ((uint8_t)80ULL));
                                                            if (!t1562) {
                                                                goto gm_lb96;
                                                            }
                                                            void * t1563 = F.l6;
                                                            void * t1564 = F.l12;
                                                            uint32_t t1565 = GM_LD(uint32_t, (((uint8_t *)t1564) + 12));
                                                            uint64_t t1566 = GM_LD(uint64_t, (((uint8_t *)t1563) + (uintptr_t)t1565 * 8));
                                                            F.l29 = t1566;
                                                            uint64_t t1567 = F.l29;
                                                            void * t1568 = F.l12;
                                                            uint16_t t1569 = GM_LD(uint16_t, (((uint8_t *)t1568) + 2));
                                                            uint64_t t1570 = (uint64_t)t1569;
                                                            uint8_t t1571 = (t1567 >= t1570);
                                                            if (t1571) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1572 = F.l6;
                                                            void * t1573 = F.l12;
                                                            uint32_t t1574 = GM_LD(uint32_t, (((uint8_t *)t1573) + 4));
                                                            void * t1575 = F.l6;
                                                            void * t1576 = F.l12;
                                                            uint32_t t1577 = GM_LD(uint32_t, (((uint8_t *)t1576) + 8));
                                                            uint64_t t1578 = GM_LD(uint64_t, (((uint8_t *)t1575) + (uintptr_t)t1577 * 8));
                                                            uint64_t t1579 = F.l29;
                                                            unsigned __int128 n1580 = (unsigned __int128)t1579;
                                                            if (n1580 >= 64) gm_trap_shift((uint64_t)n1580, "u64", gm_srcgc0h5so8ul3j, 459, 33);
                                                            uint64_t t1581 = (uint64_t)(t1578 >> (int)n1580);
                                                            GM_ST(uint64_t, (((uint8_t *)t1572) + (uintptr_t)t1574 * 8), t1581);
                                                            goto gm_lb9;
                                                        }
gm_lb96:;
                                                        {
                                                            uint8_t t1582 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1583 = (uint8_t)(t1582 == ((uint8_t)81ULL));
                                                            if (!t1583) {
                                                                goto gm_lb97;
                                                            }
                                                            void * t1584 = F.l6;
                                                            void * t1585 = F.l12;
                                                            uint32_t t1586 = GM_LD(uint32_t, (((uint8_t *)t1585) + 12));
                                                            uint64_t t1587 = GM_LD(uint64_t, (((uint8_t *)t1584) + (uintptr_t)t1586 * 8));
                                                            F.l30 = t1587;
                                                            uint64_t t1588 = F.l30;
                                                            void * t1589 = F.l12;
                                                            uint16_t t1590 = GM_LD(uint16_t, (((uint8_t *)t1589) + 2));
                                                            uint64_t t1591 = (uint64_t)t1590;
                                                            uint8_t t1592 = (t1588 >= t1591);
                                                            if (t1592) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1593 = F.l6;
                                                            void * t1594 = F.l12;
                                                            uint32_t t1595 = GM_LD(uint32_t, (((uint8_t *)t1594) + 4));
                                                            void * t1596 = F.l6;
                                                            void * t1597 = F.l12;
                                                            uint32_t t1598 = GM_LD(uint32_t, (((uint8_t *)t1597) + 8));
                                                            uint64_t t1599 = GM_LD(uint64_t, (((uint8_t *)t1596) + (uintptr_t)t1598 * 8));
                                                            void * t1600 = F.l12;
                                                            uint16_t t1601 = GM_LD(uint16_t, (((uint8_t *)t1600) + 2));
                                                            uint32_t t1602 = (uint32_t)t1601;
                                                            int64_t t1603 = gm_f_sext_g6f00aa(t1599, t1602);
                                                            uint64_t t1604 = F.l30;
                                                            uint32_t t1605 = (uint32_t)t1604;
                                                            unsigned __int128 n1606 = (unsigned __int128)t1605;
                                                            if (n1606 >= 64) gm_trap_shift((uint64_t)n1606, "i64", gm_srcgc0h5so8ul3j, 464, 34);
                                                            int64_t t1607 = (int64_t)(t1603 >> (int)n1606);
                                                            uint64_t t1608;
                                                            memset(&t1608, 0, sizeof t1608); memcpy(&t1608, ((uint8_t *)&t1607), sizeof t1608 < 8 ? sizeof t1608 : 8);
                                                            void * t1609 = F.l12;
                                                            uint16_t t1610 = GM_LD(uint16_t, (((uint8_t *)t1609) + 2));
                                                            uint32_t t1611 = (uint32_t)t1610;
                                                            uint64_t t1612 = gm_f_mask64_vvoc1f6(t1611);
                                                            uint64_t t1613 = (uint64_t)(t1608 & t1612);
                                                            GM_ST(uint64_t, (((uint8_t *)t1593) + (uintptr_t)t1595 * 8), t1613);
                                                            goto gm_lb9;
                                                        }
gm_lb97:;
                                                    }
                                                    {
                                                        {
                                                            uint8_t t1614 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1615 = (uint8_t)(t1614 == ((uint8_t)82ULL));
                                                            if (!t1615) {
                                                                goto gm_lb98;
                                                            }
                                                            void * t1616 = F.l6;
                                                            void * t1617 = F.l12;
                                                            uint32_t t1618 = GM_LD(uint32_t, (((uint8_t *)t1617) + 12));
                                                            uint64_t t1619 = GM_LD(uint64_t, (((uint8_t *)t1616) + (uintptr_t)t1618 * 8));
                                                            F.l31 = t1619;
                                                            uint64_t t1620 = F.l31;
                                                            void * t1621 = F.l12;
                                                            uint16_t t1622 = GM_LD(uint16_t, (((uint8_t *)t1621) + 2));
                                                            uint64_t t1623 = (uint64_t)t1622;
                                                            uint8_t t1624 = (t1620 >= t1623);
                                                            if (t1624) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1625 = F.l6;
                                                            void * t1626 = F.l12;
                                                            uint32_t t1627 = GM_LD(uint32_t, (((uint8_t *)t1626) + 4));
                                                            void * t1628 = F.l6;
                                                            void * t1629 = F.l12;
                                                            uint32_t t1630 = GM_LD(uint32_t, (((uint8_t *)t1629) + 8));
                                                            uint64_t t1631 = GM_LD(uint64_t, (((uint8_t *)t1628) + (uintptr_t)t1630 * 8));
                                                            uint64_t t1632 = F.l31;
                                                            unsigned __int128 n1633 = (unsigned __int128)t1632;
                                                            if (n1633 >= 64) gm_trap_shift((uint64_t)n1633, "u64", gm_srcgc0h5so8ul3j, 469, 34);
                                                            uint64_t t1634 = (uint64_t)((uint64_t)t1631 << (int)n1633);
                                                            void * t1635 = F.l12;
                                                            uint16_t t1636 = GM_LD(uint16_t, (((uint8_t *)t1635) + 2));
                                                            uint32_t t1637 = (uint32_t)t1636;
                                                            uint64_t t1638 = gm_f_mask64_vvoc1f6(t1637);
                                                            uint64_t t1639 = (uint64_t)(t1634 & t1638);
                                                            GM_ST(uint64_t, (((uint8_t *)t1625) + (uintptr_t)t1627 * 8), t1639);
                                                            goto gm_lb9;
                                                        }
gm_lb98:;
                                                        {
                                                            uint8_t t1640 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1641 = (uint8_t)(t1640 == ((uint8_t)83ULL));
                                                            if (!t1641) {
                                                                goto gm_lb99;
                                                            }
                                                            void * t1642 = F.l6;
                                                            void * t1643 = F.l12;
                                                            uint32_t t1644 = GM_LD(uint32_t, (((uint8_t *)t1643) + 12));
                                                            uint64_t t1645 = GM_LD(uint64_t, (((uint8_t *)t1642) + (uintptr_t)t1644 * 8));
                                                            F.l32 = t1645;
                                                            uint64_t t1646 = F.l32;
                                                            void * t1647 = F.l12;
                                                            uint16_t t1648 = GM_LD(uint16_t, (((uint8_t *)t1647) + 2));
                                                            uint64_t t1649 = (uint64_t)t1648;
                                                            uint8_t t1650 = (t1646 >= t1649);
                                                            if (t1650) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1651 = F.l6;
                                                            void * t1652 = F.l12;
                                                            uint32_t t1653 = GM_LD(uint32_t, (((uint8_t *)t1652) + 8));
                                                            uint64_t t1654 = GM_LD(uint64_t, (((uint8_t *)t1651) + (uintptr_t)t1653 * 8));
                                                            F.l33 = t1654;
                                                            uint64_t t1655 = F.l33;
                                                            uint64_t t1656 = F.l32;
                                                            unsigned __int128 n1657 = (unsigned __int128)t1656;
                                                            if (n1657 >= 64) gm_trap_shift((uint64_t)n1657, "u64", gm_srcgc0h5so8ul3j, 475, 29);
                                                            uint64_t t1658 = (uint64_t)((uint64_t)t1655 << (int)n1657);
                                                            void * t1659 = F.l12;
                                                            uint16_t t1660 = GM_LD(uint16_t, (((uint8_t *)t1659) + 2));
                                                            uint32_t t1661 = (uint32_t)t1660;
                                                            uint64_t t1662 = gm_f_mask64_vvoc1f6(t1661);
                                                            uint64_t t1663 = (uint64_t)(t1658 & t1662);
                                                            F.l34 = t1663;
                                                            uint64_t t1664 = F.l34;
                                                            uint64_t t1665 = F.l32;
                                                            unsigned __int128 n1666 = (unsigned __int128)t1665;
                                                            if (n1666 >= 64) gm_trap_shift((uint64_t)n1666, "u64", gm_srcgc0h5so8ul3j, 476, 25);
                                                            uint64_t t1667 = (uint64_t)(t1664 >> (int)n1666);
                                                            uint64_t t1668 = F.l33;
                                                            uint8_t t1669 = (!(t1667 == t1668));
                                                            if (t1669) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1670 = F.l6;
                                                            void * t1671 = F.l12;
                                                            uint32_t t1672 = GM_LD(uint32_t, (((uint8_t *)t1671) + 4));
                                                            uint64_t t1673 = F.l34;
                                                            GM_ST(uint64_t, (((uint8_t *)t1670) + (uintptr_t)t1672 * 8), t1673);
                                                            goto gm_lb9;
                                                        }
gm_lb99:;
                                                        {
                                                            uint8_t t1674 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1675 = (uint8_t)(t1674 == ((uint8_t)84ULL));
                                                            if (!t1675) {
                                                                goto gm_lb100;
                                                            }
                                                            void * t1676 = F.l6;
                                                            void * t1677 = F.l12;
                                                            uint32_t t1678 = GM_LD(uint32_t, (((uint8_t *)t1677) + 12));
                                                            uint64_t t1679 = GM_LD(uint64_t, (((uint8_t *)t1676) + (uintptr_t)t1678 * 8));
                                                            F.l35 = t1679;
                                                            uint64_t t1680 = F.l35;
                                                            uint8_t t1681 = ((t1680 == ((uint64_t)0ULL)));
                                                            if (t1681) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1682 = F.l6;
                                                            void * t1683 = F.l12;
                                                            uint32_t t1684 = GM_LD(uint32_t, (((uint8_t *)t1683) + 4));
                                                            void * t1685 = F.l6;
                                                            void * t1686 = F.l12;
                                                            uint32_t t1687 = GM_LD(uint32_t, (((uint8_t *)t1686) + 8));
                                                            uint64_t t1688 = GM_LD(uint64_t, (((uint8_t *)t1685) + (uintptr_t)t1687 * 8));
                                                            uint64_t t1689 = F.l35;
                                                            if (t1689 == 0) gm_trap("division by zero", gm_srcgc0h5so8ul3j, 482, 33);
                                                            uint64_t t1690 = (uint64_t)(t1688 / t1689);
                                                            GM_ST(uint64_t, (((uint8_t *)t1682) + (uintptr_t)t1684 * 8), t1690);
                                                            goto gm_lb9;
                                                        }
gm_lb100:;
                                                        {
                                                            uint8_t t1691 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1692 = (uint8_t)(t1691 == ((uint8_t)85ULL));
                                                            if (!t1692) {
                                                                goto gm_lb101;
                                                            }
                                                            void * t1693 = F.l6;
                                                            void * t1694 = F.l12;
                                                            uint32_t t1695 = GM_LD(uint32_t, (((uint8_t *)t1694) + 12));
                                                            uint64_t t1696 = GM_LD(uint64_t, (((uint8_t *)t1693) + (uintptr_t)t1695 * 8));
                                                            F.l36 = t1696;
                                                            uint64_t t1697 = F.l36;
                                                            uint8_t t1698 = ((t1697 == ((uint64_t)0ULL)));
                                                            if (t1698) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1699 = F.l6;
                                                            void * t1700 = F.l12;
                                                            uint32_t t1701 = GM_LD(uint32_t, (((uint8_t *)t1700) + 4));
                                                            void * t1702 = F.l6;
                                                            void * t1703 = F.l12;
                                                            uint32_t t1704 = GM_LD(uint32_t, (((uint8_t *)t1703) + 8));
                                                            uint64_t t1705 = GM_LD(uint64_t, (((uint8_t *)t1702) + (uintptr_t)t1704 * 8));
                                                            uint64_t t1706 = F.l36;
                                                            if (t1706 == 0) gm_trap("division by zero", gm_srcgc0h5so8ul3j, 487, 33);
                                                            uint64_t t1707 = (uint64_t)(t1705 % t1706);
                                                            GM_ST(uint64_t, (((uint8_t *)t1699) + (uintptr_t)t1701 * 8), t1707);
                                                            goto gm_lb9;
                                                        }
gm_lb101:;
                                                        {
                                                            uint8_t t1708 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1709 = (uint8_t)(t1708 == ((uint8_t)86ULL));
                                                            if (!t1709) {
                                                                goto gm_lb102;
                                                            }
                                                            void * t1710 = F.l6;
                                                            void * t1711 = F.l12;
                                                            uint32_t t1712 = GM_LD(uint32_t, (((uint8_t *)t1711) + 8));
                                                            uint64_t t1713 = GM_LD(uint64_t, (((uint8_t *)t1710) + (uintptr_t)t1712 * 8));
                                                            void * t1714 = F.l12;
                                                            uint16_t t1715 = GM_LD(uint16_t, (((uint8_t *)t1714) + 2));
                                                            uint32_t t1716 = (uint32_t)t1715;
                                                            int64_t t1717 = gm_f_sext_g6f00aa(t1713, t1716);
                                                            F.l37 = t1717;
                                                            void * t1718 = F.l6;
                                                            void * t1719 = F.l12;
                                                            uint32_t t1720 = GM_LD(uint32_t, (((uint8_t *)t1719) + 12));
                                                            uint64_t t1721 = GM_LD(uint64_t, (((uint8_t *)t1718) + (uintptr_t)t1720 * 8));
                                                            void * t1722 = F.l12;
                                                            uint16_t t1723 = GM_LD(uint16_t, (((uint8_t *)t1722) + 2));
                                                            uint32_t t1724 = (uint32_t)t1723;
                                                            int64_t t1725 = gm_f_sext_g6f00aa(t1721, t1724);
                                                            F.l38 = t1725;
                                                            int64_t t1726 = F.l38;
                                                            uint8_t t1727 = ((t1726 == ((int64_t)0LL)));
                                                            if (t1727) {
                                                                F.l104 = ((uint8_t)1);
                                                            } else {
                                                                int64_t t1728 = F.l38;
                                                                uint8_t t1729 = ((t1728 == ((int64_t)-1LL)));
                                                                if (t1729) {
                                                                    int64_t t1730 = F.l37;
                                                                    void * t1731 = F.l12;
                                                                    uint16_t t1732 = GM_LD(uint16_t, (((uint8_t *)t1731) + 2));
                                                                    uint32_t t1733 = (uint32_t)t1732;
                                                                    int64_t t1734 = gm_f_lo64_91giin8(t1733);
                                                                    uint8_t t1735 = ((t1730 == t1734));
                                                                    F.l105 = t1735;
                                                                } else {
                                                                    F.l105 = ((uint8_t)0);
                                                                }
                                                                uint8_t t1736 = F.l105;
                                                                F.l104 = t1736;
                                                            }
                                                            uint8_t t1737 = F.l104;
                                                            if (t1737) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1738 = F.l6;
                                                            void * t1739 = F.l12;
                                                            uint32_t t1740 = GM_LD(uint32_t, (((uint8_t *)t1739) + 4));
                                                            int64_t t1741 = F.l37;
                                                            int64_t t1742 = F.l38;
                                                            if (t1742 == 0) gm_trap("division by zero", gm_srcgc0h5so8ul3j, 493, 34);
                                                            if (t1741 == ((int64_t)(-9223372036854775807LL - 1)) && t1742 == (int64_t)-1) gm_trap("integer overflow in `/`", gm_srcgc0h5so8ul3j, 493, 34);
                                                            int64_t t1743 = (int64_t)(t1741 / t1742);
                                                            uint64_t t1744;
                                                            memset(&t1744, 0, sizeof t1744); memcpy(&t1744, ((uint8_t *)&t1743), sizeof t1744 < 8 ? sizeof t1744 : 8);
                                                            void * t1745 = F.l12;
                                                            uint16_t t1746 = GM_LD(uint16_t, (((uint8_t *)t1745) + 2));
                                                            uint32_t t1747 = (uint32_t)t1746;
                                                            uint64_t t1748 = gm_f_mask64_vvoc1f6(t1747);
                                                            uint64_t t1749 = (uint64_t)(t1744 & t1748);
                                                            GM_ST(uint64_t, (((uint8_t *)t1738) + (uintptr_t)t1740 * 8), t1749);
                                                            goto gm_lb9;
                                                        }
gm_lb102:;
                                                        {
                                                            uint8_t t1750 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1751 = (uint8_t)(t1750 == ((uint8_t)87ULL));
                                                            if (!t1751) {
                                                                goto gm_lb103;
                                                            }
                                                            void * t1752 = F.l6;
                                                            void * t1753 = F.l12;
                                                            uint32_t t1754 = GM_LD(uint32_t, (((uint8_t *)t1753) + 8));
                                                            uint64_t t1755 = GM_LD(uint64_t, (((uint8_t *)t1752) + (uintptr_t)t1754 * 8));
                                                            void * t1756 = F.l12;
                                                            uint16_t t1757 = GM_LD(uint16_t, (((uint8_t *)t1756) + 2));
                                                            uint32_t t1758 = (uint32_t)t1757;
                                                            int64_t t1759 = gm_f_sext_g6f00aa(t1755, t1758);
                                                            F.l39 = t1759;
                                                            void * t1760 = F.l6;
                                                            void * t1761 = F.l12;
                                                            uint32_t t1762 = GM_LD(uint32_t, (((uint8_t *)t1761) + 12));
                                                            uint64_t t1763 = GM_LD(uint64_t, (((uint8_t *)t1760) + (uintptr_t)t1762 * 8));
                                                            void * t1764 = F.l12;
                                                            uint16_t t1765 = GM_LD(uint16_t, (((uint8_t *)t1764) + 2));
                                                            uint32_t t1766 = (uint32_t)t1765;
                                                            int64_t t1767 = gm_f_sext_g6f00aa(t1763, t1766);
                                                            F.l40 = t1767;
                                                            int64_t t1768 = F.l40;
                                                            uint8_t t1769 = ((t1768 == ((int64_t)0LL)));
                                                            if (t1769) {
                                                                F.l106 = ((uint8_t)1);
                                                            } else {
                                                                int64_t t1770 = F.l40;
                                                                uint8_t t1771 = ((t1770 == ((int64_t)-1LL)));
                                                                if (t1771) {
                                                                    int64_t t1772 = F.l39;
                                                                    void * t1773 = F.l12;
                                                                    uint16_t t1774 = GM_LD(uint16_t, (((uint8_t *)t1773) + 2));
                                                                    uint32_t t1775 = (uint32_t)t1774;
                                                                    int64_t t1776 = gm_f_lo64_91giin8(t1775);
                                                                    uint8_t t1777 = ((t1772 == t1776));
                                                                    F.l107 = t1777;
                                                                } else {
                                                                    F.l107 = ((uint8_t)0);
                                                                }
                                                                uint8_t t1778 = F.l107;
                                                                F.l106 = t1778;
                                                            }
                                                            uint8_t t1779 = F.l106;
                                                            if (t1779) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1780 = F.l6;
                                                            void * t1781 = F.l12;
                                                            uint32_t t1782 = GM_LD(uint32_t, (((uint8_t *)t1781) + 4));
                                                            int64_t t1783 = F.l39;
                                                            int64_t t1784 = F.l40;
                                                            if (t1784 == 0) gm_trap("division by zero", gm_srcgc0h5so8ul3j, 499, 34);
                                                            if (t1783 == ((int64_t)(-9223372036854775807LL - 1)) && t1784 == (int64_t)-1) gm_trap("integer overflow in `%`", gm_srcgc0h5so8ul3j, 499, 34);
                                                            int64_t t1785 = (int64_t)(t1783 % t1784);
                                                            uint64_t t1786;
                                                            memset(&t1786, 0, sizeof t1786); memcpy(&t1786, ((uint8_t *)&t1785), sizeof t1786 < 8 ? sizeof t1786 : 8);
                                                            void * t1787 = F.l12;
                                                            uint16_t t1788 = GM_LD(uint16_t, (((uint8_t *)t1787) + 2));
                                                            uint32_t t1789 = (uint32_t)t1788;
                                                            uint64_t t1790 = gm_f_mask64_vvoc1f6(t1789);
                                                            uint64_t t1791 = (uint64_t)(t1786 & t1790);
                                                            GM_ST(uint64_t, (((uint8_t *)t1780) + (uintptr_t)t1782 * 8), t1791);
                                                            goto gm_lb9;
                                                        }
gm_lb103:;
                                                        {
                                                            uint8_t t1792 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1793 = (uint8_t)(t1792 == ((uint8_t)88ULL));
                                                            if (!t1793) {
                                                                goto gm_lb104;
                                                            }
                                                            void * t1794 = F.l6;
                                                            void * t1795 = F.l5;
                                                            void * t1796 = GM_LD(void *, (((uint8_t *)t1795) + 8));
                                                            uint32_t t1797 = GM_LD(uint32_t, (((uint8_t *)t1796) + 88));
                                                            uint64_t t1798 = GM_LD(uint64_t, (((uint8_t *)t1794) + (uintptr_t)t1797 * 8));
                                                            uint64_t t1799 = gm_f_us_cuv01fp(t1798);
                                                            void * t1800 = GM_INT_TO_PTR(t1799);
                                                            F.l108 = t1800;
                                                            uint8_t t1801 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l108)) != 0);
                                                            if (t1801) {
                                                                void * t1802 = GM_LD(void *, ((uint8_t *)&F.l108));
                                                                F.l41 = t1802;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1803 = F.l12;
                                                            uint32_t t1804 = GM_LD(uint32_t, (((uint8_t *)t1803) + 8));
                                                            uint64_t t1805 = (uint64_t)t1804;
                                                            F.l42 = t1805;
                                                            void * t1806 = F.l41;
                                                            void * t1807 = GM_LD(void *, (((uint8_t *)t1806) + 64));
                                                            uint64_t t1808 = F.l42;
                                                            uint64_t t1809 = GM_LD(uint64_t, (((uint8_t *)t1807) + (uintptr_t)t1808 * 8));
                                                            uint8_t t1810 = (!(t1809 == ((uint64_t)0ULL)));
                                                            if (t1810) {
                                                                F.l109 = ((uint8_t)1);
                                                            } else {
                                                                void * t1811 = F.l41;
                                                                void * t1812 = GM_LD(void *, (((uint8_t *)t1811) + 16));
                                                                void * t1813 = GM_LD(void *, (((uint8_t *)t1812) + 112));
                                                                uint64_t t1814 = F.l42;
                                                                uint8_t t1815 = GM_LD(uint8_t, (((uint8_t *)t1813) + (uintptr_t)t1814 * 1));
                                                                F.l109 = t1815;
                                                            }
                                                            uint8_t t1816 = F.l109;
                                                            if (t1816) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1817 = F.l6;
                                                            void * t1818 = F.l12;
                                                            uint32_t t1819 = GM_LD(uint32_t, (((uint8_t *)t1818) + 4));
                                                            void * t1820 = F.l41;
                                                            void * t1821 = GM_LD(void *, (((uint8_t *)t1820) + 48));
                                                            void * t1822 = F.l41;
                                                            void * t1823 = GM_LD(void *, (((uint8_t *)t1822) + 16));
                                                            void * t1824 = GM_LD(void *, (((uint8_t *)t1823) + 64));
                                                            uint64_t t1825 = F.l42;
                                                            uint64_t t1826 = GM_LD(uint64_t, (((uint8_t *)t1824) + (uintptr_t)t1825 * 8));
                                                            uint64_t t1827 = gm_f_us_cuv01fp(t1826);
                                                            void * t1828 = F.l12;
                                                            uint32_t t1829 = GM_LD(uint32_t, (((uint8_t *)t1828) + 12));
                                                            uint64_t t1830 = (uint64_t)t1829;
                                                            uint64_t r1831; bool o1832 = __builtin_add_overflow(t1827, t1830, &r1831);
                                                            if (o1832) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 505, 52);
                                                            uint64_t t1833 = r1831;
                                                            void * t1834 = (void *)(((uint8_t *)t1821) + (uintptr_t)t1833 * 1);
                                                            void * t1835 = t1834;
                                                            void * t1836 = F.l12;
                                                            uint8_t t1837 = GM_LD(uint8_t, (((uint8_t *)t1836) + 1));
                                                            uint64_t t1838 = gm_f_ldn_94iknnm(t1835, t1837);
                                                            GM_ST(uint64_t, (((uint8_t *)t1817) + (uintptr_t)t1819 * 8), t1838);
                                                            goto gm_lb9;
                                                        }
gm_lb104:;
                                                        {
                                                            uint8_t t1839 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1840 = (uint8_t)(t1839 == ((uint8_t)89ULL));
                                                            if (!t1840) {
                                                                goto gm_lb105;
                                                            }
                                                            void * t1841 = F.l6;
                                                            void * t1842 = F.l5;
                                                            void * t1843 = GM_LD(void *, (((uint8_t *)t1842) + 8));
                                                            uint32_t t1844 = GM_LD(uint32_t, (((uint8_t *)t1843) + 88));
                                                            uint64_t t1845 = GM_LD(uint64_t, (((uint8_t *)t1841) + (uintptr_t)t1844 * 8));
                                                            uint64_t t1846 = gm_f_us_cuv01fp(t1845);
                                                            void * t1847 = GM_INT_TO_PTR(t1846);
                                                            F.l110 = t1847;
                                                            uint8_t t1848 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l110)) != 0);
                                                            if (t1848) {
                                                                void * t1849 = GM_LD(void *, ((uint8_t *)&F.l110));
                                                                F.l43 = t1849;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1850 = F.l12;
                                                            uint32_t t1851 = GM_LD(uint32_t, (((uint8_t *)t1850) + 4));
                                                            uint64_t t1852 = (uint64_t)t1851;
                                                            F.l44 = t1852;
                                                            void * t1853 = F.l43;
                                                            void * t1854 = GM_LD(void *, (((uint8_t *)t1853) + 64));
                                                            uint64_t t1855 = F.l44;
                                                            uint64_t t1856 = GM_LD(uint64_t, (((uint8_t *)t1854) + (uintptr_t)t1855 * 8));
                                                            uint8_t t1857 = (!(t1856 == ((uint64_t)0ULL)));
                                                            if (t1857) {
                                                                F.l111 = ((uint8_t)1);
                                                            } else {
                                                                void * t1858 = F.l43;
                                                                void * t1859 = GM_LD(void *, (((uint8_t *)t1858) + 16));
                                                                void * t1860 = GM_LD(void *, (((uint8_t *)t1859) + 112));
                                                                uint64_t t1861 = F.l44;
                                                                uint8_t t1862 = GM_LD(uint8_t, (((uint8_t *)t1860) + (uintptr_t)t1861 * 1));
                                                                F.l111 = t1862;
                                                            }
                                                            uint8_t t1863 = F.l111;
                                                            if (t1863) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1864 = F.l43;
                                                            void * t1865 = GM_LD(void *, (((uint8_t *)t1864) + 48));
                                                            void * t1866 = F.l43;
                                                            void * t1867 = GM_LD(void *, (((uint8_t *)t1866) + 16));
                                                            void * t1868 = GM_LD(void *, (((uint8_t *)t1867) + 64));
                                                            uint64_t t1869 = F.l44;
                                                            uint64_t t1870 = GM_LD(uint64_t, (((uint8_t *)t1868) + (uintptr_t)t1869 * 8));
                                                            uint64_t t1871 = gm_f_us_cuv01fp(t1870);
                                                            void * t1872 = F.l12;
                                                            uint32_t t1873 = GM_LD(uint32_t, (((uint8_t *)t1872) + 12));
                                                            uint64_t t1874 = (uint64_t)t1873;
                                                            uint64_t r1875; bool o1876 = __builtin_add_overflow(t1871, t1874, &r1875);
                                                            if (o1876) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 511, 40);
                                                            uint64_t t1877 = r1875;
                                                            void * t1878 = (void *)(((uint8_t *)t1865) + (uintptr_t)t1877 * 1);
                                                            void * t1879 = t1878;
                                                            void * t1880 = F.l12;
                                                            uint8_t t1881 = GM_LD(uint8_t, (((uint8_t *)t1880) + 1));
                                                            void * t1882 = F.l6;
                                                            void * t1883 = F.l12;
                                                            uint32_t t1884 = GM_LD(uint32_t, (((uint8_t *)t1883) + 8));
                                                            uint64_t t1885 = GM_LD(uint64_t, (((uint8_t *)t1882) + (uintptr_t)t1884 * 8));
                                                            gm_f_stn_cbrtno6(t1879, t1881, t1885);
                                                            goto gm_lb9;
                                                        }
gm_lb105:;
                                                        {
                                                            uint8_t t1886 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1887 = (uint8_t)(t1886 == ((uint8_t)90ULL));
                                                            if (!t1887) {
                                                                goto gm_lb106;
                                                            }
                                                            void * t1888 = F.l6;
                                                            void * t1889 = F.l12;
                                                            uint32_t t1890 = GM_LD(uint32_t, (((uint8_t *)t1889) + 12));
                                                            uint64_t t1891 = GM_LD(uint64_t, (((uint8_t *)t1888) + (uintptr_t)t1890 * 8));
                                                            F.l45 = t1891;
                                                            uint64_t t1892 = F.l45;
                                                            uint8_t t1893 = ((t1892 == ((uint64_t)0ULL)));
                                                            if (t1893) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1894 = F.l6;
                                                            void * t1895 = F.l12;
                                                            uint32_t t1896 = GM_LD(uint32_t, (((uint8_t *)t1895) + 4));
                                                            uint64_t t1897 = F.l45;
                                                            GM_ST(uint64_t, (((uint8_t *)t1894) + (uintptr_t)t1896 * 8), t1897);
                                                            goto gm_lb9;
                                                        }
gm_lb106:;
                                                        {
                                                            uint8_t t1898 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1899 = (uint8_t)(t1898 == ((uint8_t)91ULL));
                                                            if (!t1899) {
                                                                goto gm_lb107;
                                                            }
                                                            void * t1900 = F.l6;
                                                            void * t1901 = F.l12;
                                                            uint32_t t1902 = GM_LD(uint32_t, (((uint8_t *)t1901) + 12));
                                                            uint32_t t1903 = (uint32_t)(t1902 & ((uint32_t)65535ULL));
                                                            uint64_t t1904 = GM_LD(uint64_t, (((uint8_t *)t1900) + (uintptr_t)t1903 * 8));
                                                            F.l46 = t1904;
                                                            void * t1905 = F.l6;
                                                            void * t1906 = F.l12;
                                                            uint32_t t1907 = GM_LD(uint32_t, (((uint8_t *)t1906) + 12));
                                                            unsigned __int128 n1908 = (unsigned __int128)((uint64_t)16ULL);
                                                            if (n1908 >= 32) gm_trap_shift((uint64_t)n1908, "u32", gm_srcgc0h5so8ul3j, 520, 32);
                                                            uint32_t t1909 = (uint32_t)(t1907 >> (int)n1908);
                                                            uint64_t t1910 = GM_LD(uint64_t, (((uint8_t *)t1905) + (uintptr_t)t1909 * 8));
                                                            F.l47 = t1910;
                                                            void * t1911 = F.l12;
                                                            uint8_t t1912 = GM_LD(uint8_t, (((uint8_t *)t1911) + 1));
                                                            uint8_t t1913 = (uint8_t)(t1912 & ((uint8_t)2ULL));
                                                            uint8_t t1914 = (!(t1913 == ((uint8_t)0ULL)));
                                                            if (t1914) {
                                                                uint64_t t1915 = F.l47;
                                                                uint64_t r1916; bool o1917 = __builtin_add_overflow(t1915, ((uint64_t)1ULL), &r1916);
                                                                uint64_t t1918 = o1917 ? (1 ? ((uint64_t)18446744073709551615ULL) : ((uint64_t)0ULL)) : r1916;
                                                                F.l47 = t1918;
                                                            }
                                                            uint64_t t1919 = F.l46;
                                                            uint64_t t1920 = F.l47;
                                                            uint8_t t1921 = (t1919 > t1920);
                                                            if (t1921) {
                                                                F.l112 = ((uint8_t)1);
                                                            } else {
                                                                void * t1922 = F.l12;
                                                                uint8_t t1923 = GM_LD(uint8_t, (((uint8_t *)t1922) + 1));
                                                                uint8_t t1924 = (uint8_t)(t1923 & ((uint8_t)1ULL));
                                                                uint8_t t1925 = (!(t1924 == ((uint8_t)0ULL)));
                                                                if (t1925) {
                                                                    uint64_t t1926 = F.l47;
                                                                    void * t1927 = F.l6;
                                                                    void * t1928 = F.l12;
                                                                    uint32_t t1929 = GM_LD(uint32_t, (((uint8_t *)t1928) + 8));
                                                                    uint64_t t1930 = (uint64_t)t1929;
                                                                    uint64_t r1931; bool o1932 = __builtin_add_overflow(t1930, ((uint64_t)1ULL), &r1931);
                                                                    if (o1932) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 522, 67);
                                                                    uint64_t t1933 = r1931;
                                                                    uint64_t t1934 = GM_LD(uint64_t, (((uint8_t *)t1927) + (uintptr_t)t1933 * 8));
                                                                    uint8_t t1935 = (t1926 > t1934);
                                                                    F.l113 = t1935;
                                                                } else {
                                                                    F.l113 = ((uint8_t)0);
                                                                }
                                                                uint8_t t1936 = F.l113;
                                                                F.l112 = t1936;
                                                            }
                                                            uint8_t t1937 = F.l112;
                                                            if (t1937) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1938 = F.l0;
                                                            uint64_t t1939 = GM_LD(uint64_t, (((uint8_t *)t1938) + 104));
                                                            if (!((uint64_t)(t1939) <= 255ULL)) gm_trap("integer conversion out of range", gm_srcgc0h5so8ul3j, 523, 27);
                                                            uint8_t t1940 = (uint8_t)t1939;
                                                            F.l48 = t1940;
                                                            void * t1941 = F.l6;
                                                            void * t1942 = F.l12;
                                                            uint32_t t1943 = GM_LD(uint32_t, (((uint8_t *)t1942) + 4));
                                                            uint64_t t1944 = (uint64_t)t1943;
                                                            void * t1945 = gm_f_fat_pnqciib(t1941, t1944);
                                                            uint8_t t1946 = F.l48;
                                                            void * t1947 = F.l6;
                                                            void * t1948 = F.l12;
                                                            uint32_t t1949 = GM_LD(uint32_t, (((uint8_t *)t1948) + 8));
                                                            uint64_t t1950 = GM_LD(uint64_t, (((uint8_t *)t1947) + (uintptr_t)t1949 * 8));
                                                            uint64_t t1951 = F.l46;
                                                            void * t1952 = F.l12;
                                                            uint16_t t1953 = GM_LD(uint16_t, (((uint8_t *)t1952) + 2));
                                                            uint64_t t1954 = (uint64_t)t1953;
                                                            uint64_t t1955 = (uint64_t)((uint64_t)t1951 * (uint64_t)t1954);
                                                            uint64_t t1956 = (uint64_t)((uint64_t)t1950 + (uint64_t)t1955);
                                                            gm_f_stn_cbrtno6(t1945, t1946, t1956);
                                                            void * t1957 = F.l6;
                                                            void * t1958 = F.l12;
                                                            uint32_t t1959 = GM_LD(uint32_t, (((uint8_t *)t1958) + 4));
                                                            uint64_t t1960 = (uint64_t)t1959;
                                                            uint8_t t1961 = F.l48;
                                                            uint64_t t1962 = (uint64_t)t1961;
                                                            uint64_t r1963; bool o1964 = __builtin_add_overflow(t1960, t1962, &r1963);
                                                            if (o1964) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 525, 35);
                                                            uint64_t t1965 = r1963;
                                                            void * t1966 = gm_f_fat_pnqciib(t1957, t1965);
                                                            uint8_t t1967 = F.l48;
                                                            uint64_t t1968 = F.l47;
                                                            uint64_t t1969 = F.l46;
                                                            uint64_t r1970; bool o1971 = __builtin_sub_overflow(t1968, t1969, &r1970);
                                                            if (o1971) gm_trap("integer overflow in `-`", gm_srcgc0h5so8ul3j, 525, 64);
                                                            uint64_t t1972 = r1970;
                                                            gm_f_stn_cbrtno6(t1966, t1967, t1972);
                                                            goto gm_lb9;
                                                        }
gm_lb107:;
                                                        {
                                                            uint8_t t1973 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1974 = (uint8_t)(t1973 == ((uint8_t)92ULL));
                                                            if (!t1974) {
                                                                goto gm_lb108;
                                                            }
                                                            void * t1975 = F.l6;
                                                            void * t1976 = F.l12;
                                                            uint32_t t1977 = GM_LD(uint32_t, (((uint8_t *)t1976) + 4));
                                                            uint64_t t1978 = GM_LD(uint64_t, (((uint8_t *)t1975) + (uintptr_t)t1977 * 8));
                                                            void * t1979 = F.l12;
                                                            uint32_t t1980 = GM_LD(uint32_t, (((uint8_t *)t1979) + 8));
                                                            uint64_t t1981 = (uint64_t)t1980;
                                                            uint64_t t1982 = (uint64_t)(t1978 & t1981);
                                                            uint8_t t1983 = (!(t1982 == ((uint64_t)0ULL)));
                                                            if (t1983) {
                                                                goto gm_lb6;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb108:;
                                                        {
                                                            uint8_t t1984 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1985 = (uint8_t)(t1984 == ((uint8_t)93ULL));
                                                            if (!t1985) {
                                                                goto gm_lb109;
                                                            }
                                                            void * t1986 = F.l6;
                                                            void * t1987 = F.l12;
                                                            uint32_t t1988 = GM_LD(uint32_t, (((uint8_t *)t1987) + 4));
                                                            uint64_t t1989 = GM_LD(uint64_t, (((uint8_t *)t1986) + (uintptr_t)t1988 * 8));
                                                            void * t1990 = F.l6;
                                                            void * t1991 = F.l12;
                                                            uint32_t t1992 = GM_LD(uint32_t, (((uint8_t *)t1991) + 8));
                                                            uint64_t t1993 = GM_LD(uint64_t, (((uint8_t *)t1990) + (uintptr_t)t1992 * 8));
                                                            uint8_t t1994 = (t1989 >= t1993);
                                                            if (t1994) {
                                                                goto gm_lb6;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb109:;
                                                        {
                                                            uint8_t t1995 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1996 = (uint8_t)(t1995 == ((uint8_t)94ULL));
                                                            if (!t1996) {
                                                                goto gm_lb110;
                                                            }
                                                            void * t1997 = F.l6;
                                                            void * t1998 = F.l12;
                                                            uint32_t t1999 = GM_LD(uint32_t, (((uint8_t *)t1998) + 8));
                                                            uint64_t t2000 = GM_LD(uint64_t, (((uint8_t *)t1997) + (uintptr_t)t1999 * 8));
                                                            F.l49 = t2000;
                                                            void * t2001 = F.l12;
                                                            uint8_t t2002 = GM_LD(uint8_t, (((uint8_t *)t2001) + 1));
                                                            uint8_t t2003 = (uint8_t)(t2002 & ((uint8_t)2ULL));
                                                            uint8_t t2004 = (!(t2003 == ((uint8_t)0ULL)));
                                                            if (t2004) {
                                                                uint64_t t2005 = F.l49;
                                                                uint64_t r2006; bool o2007 = __builtin_add_overflow(t2005, ((uint64_t)1ULL), &r2006);
                                                                uint64_t t2008 = o2007 ? (1 ? ((uint64_t)18446744073709551615ULL) : ((uint64_t)0ULL)) : r2006;
                                                                F.l49 = t2008;
                                                            }
                                                            void * t2009 = F.l6;
                                                            void * t2010 = F.l12;
                                                            uint32_t t2011 = GM_LD(uint32_t, (((uint8_t *)t2010) + 4));
                                                            uint64_t t2012 = GM_LD(uint64_t, (((uint8_t *)t2009) + (uintptr_t)t2011 * 8));
                                                            uint64_t t2013 = F.l49;
                                                            uint8_t t2014 = (t2012 > t2013);
                                                            if (t2014) {
                                                                F.l114 = ((uint8_t)1);
                                                            } else {
                                                                void * t2015 = F.l12;
                                                                uint8_t t2016 = GM_LD(uint8_t, (((uint8_t *)t2015) + 1));
                                                                uint8_t t2017 = (uint8_t)(t2016 & ((uint8_t)1ULL));
                                                                uint8_t t2018 = (!(t2017 == ((uint8_t)0ULL)));
                                                                if (t2018) {
                                                                    uint64_t t2019 = F.l49;
                                                                    void * t2020 = F.l6;
                                                                    void * t2021 = F.l12;
                                                                    uint32_t t2022 = GM_LD(uint32_t, (((uint8_t *)t2021) + 12));
                                                                    uint64_t t2023 = GM_LD(uint64_t, (((uint8_t *)t2020) + (uintptr_t)t2022 * 8));
                                                                    uint8_t t2024 = (t2019 > t2023);
                                                                    F.l115 = t2024;
                                                                } else {
                                                                    F.l115 = ((uint8_t)0);
                                                                }
                                                                uint8_t t2025 = F.l115;
                                                                F.l114 = t2025;
                                                            }
                                                            uint8_t t2026 = F.l114;
                                                            if (t2026) {
                                                                goto gm_lb6;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb110:;
                                                        {
                                                            uint8_t t2027 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t2028 = (uint8_t)(t2027 == ((uint8_t)95ULL));
                                                            if (!t2028) {
                                                                goto gm_lb111;
                                                            }
                                                            void * t2029 = F.l0;
                                                            void * t2030 = F.l6;
                                                            void * t2031 = F.l12;
                                                            uint32_t t2032 = GM_LD(uint32_t, (((uint8_t *)t2031) + 8));
                                                            uint64_t t2033 = GM_LD(uint64_t, (((uint8_t *)t2030) + (uintptr_t)t2032 * 8));
                                                            void * t2034 = F.l12;
                                                            uint32_t t2035 = GM_LD(uint32_t, (((uint8_t *)t2034) + 12));
                                                            uint64_t t2036 = (uint64_t)t2035;
                                                            uint64_t t2037 = (uint64_t)((uint64_t)t2033 + (uint64_t)t2036);
                                                            void * t2038 = F.l12;
                                                            uint16_t t2039 = GM_LD(uint16_t, (((uint8_t *)t2038) + 2));
                                                            uint64_t t2040 = (uint64_t)t2039;
                                                            void * t2041 = F.l12;
                                                            uint8_t t2042 = GM_LD(uint8_t, (((uint8_t *)t2041) + 1));
                                                            uint64_t t2043 = (uint64_t)t2042;
                                                            unsigned __int128 n2044 = (unsigned __int128)t2043;
                                                            if (n2044 >= 64) gm_trap_shift((uint64_t)n2044, "u64", gm_srcgc0h5so8ul3j, 535, 69);
                                                            uint64_t r2045 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n2044);
                                                            bool o2046 = (uint64_t)(r2045 >> (int)n2044) != ((uint64_t)1ULL);
                                                            if (o2046) gm_trap("integer overflow in `<<`", gm_srcgc0h5so8ul3j, 535, 69);
                                                            uint64_t t2047 = r2045;
                                                            void * t2048 = gm_f_vm_view_fo2var1(t2029, t2037, t2040, t2047, ((uint8_t)0));
                                                            F.l116 = t2048;
                                                            uint8_t t2049 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l116)) != 0);
                                                            if (t2049) {
                                                                void * t2050 = GM_LD(void *, ((uint8_t *)&F.l116));
                                                                F.l50 = t2050;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t2051 = F.l6;
                                                            void * t2052 = F.l12;
                                                            uint32_t t2053 = GM_LD(uint32_t, (((uint8_t *)t2052) + 4));
                                                            uint64_t t2054 = (uint64_t)t2053;
                                                            void * t2055 = gm_f_fat_pnqciib(t2051, t2054);
                                                            void * t2056 = F.l12;
                                                            uint16_t t2057 = GM_LD(uint16_t, (((uint8_t *)t2056) + 2));
                                                            uint64_t t2058 = ((uintptr_t)t2057) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2059;
                                                            GM_ST(void *, (uint8_t *)&t2059, (void *)(((uint8_t *)t2055 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2059 + 8, (uintptr_t)(t2058));
                                                            void * t2060 = F.l50;
                                                            void * t2061 = F.l12;
                                                            uint16_t t2062 = GM_LD(uint16_t, (((uint8_t *)t2061) + 2));
                                                            uint64_t t2063 = ((uintptr_t)t2062) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2064;
                                                            GM_ST(void *, (uint8_t *)&t2064, (void *)(((uint8_t *)t2060 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2064 + 8, (uintptr_t)(t2063));
                                                            gm_b16_8 t2065 = GM_LD(gm_b16_8, ((uint8_t *)&t2064));
                                                            gm_f_copy_from_f7j6p05(t2059, t2065);
                                                            goto gm_lb9;
                                                        }
gm_lb111:;
                                                        {
                                                            uint8_t t2066 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t2067 = (uint8_t)(t2066 == ((uint8_t)96ULL));
                                                            if (!t2067) {
                                                                goto gm_lb112;
                                                            }
                                                            void * t2068 = F.l0;
                                                            void * t2069 = F.l6;
                                                            void * t2070 = F.l12;
                                                            uint32_t t2071 = GM_LD(uint32_t, (((uint8_t *)t2070) + 4));
                                                            uint64_t t2072 = GM_LD(uint64_t, (((uint8_t *)t2069) + (uintptr_t)t2071 * 8));
                                                            void * t2073 = F.l12;
                                                            uint32_t t2074 = GM_LD(uint32_t, (((uint8_t *)t2073) + 12));
                                                            uint64_t t2075 = (uint64_t)t2074;
                                                            uint64_t t2076 = (uint64_t)((uint64_t)t2072 + (uint64_t)t2075);
                                                            void * t2077 = F.l12;
                                                            uint16_t t2078 = GM_LD(uint16_t, (((uint8_t *)t2077) + 2));
                                                            uint64_t t2079 = (uint64_t)t2078;
                                                            void * t2080 = F.l12;
                                                            uint8_t t2081 = GM_LD(uint8_t, (((uint8_t *)t2080) + 1));
                                                            uint64_t t2082 = (uint64_t)t2081;
                                                            unsigned __int128 n2083 = (unsigned __int128)t2082;
                                                            if (n2083 >= 64) gm_trap_shift((uint64_t)n2083, "u64", gm_srcgc0h5so8ul3j, 539, 69);
                                                            uint64_t r2084 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n2083);
                                                            bool o2085 = (uint64_t)(r2084 >> (int)n2083) != ((uint64_t)1ULL);
                                                            if (o2085) gm_trap("integer overflow in `<<`", gm_srcgc0h5so8ul3j, 539, 69);
                                                            uint64_t t2086 = r2084;
                                                            void * t2087 = gm_f_vm_view_fo2var1(t2068, t2076, t2079, t2086, ((uint8_t)1));
                                                            F.l117 = t2087;
                                                            uint8_t t2088 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l117)) != 0);
                                                            if (t2088) {
                                                                void * t2089 = GM_LD(void *, ((uint8_t *)&F.l117));
                                                                F.l51 = t2089;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t2090 = F.l51;
                                                            void * t2091 = F.l12;
                                                            uint16_t t2092 = GM_LD(uint16_t, (((uint8_t *)t2091) + 2));
                                                            uint64_t t2093 = ((uintptr_t)t2092) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2094;
                                                            GM_ST(void *, (uint8_t *)&t2094, (void *)(((uint8_t *)t2090 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2094 + 8, (uintptr_t)(t2093));
                                                            void * t2095 = F.l6;
                                                            void * t2096 = F.l12;
                                                            uint32_t t2097 = GM_LD(uint32_t, (((uint8_t *)t2096) + 8));
                                                            uint64_t t2098 = (uint64_t)t2097;
                                                            void * t2099 = gm_f_fat_pnqciib(t2095, t2098);
                                                            void * t2100 = F.l12;
                                                            uint16_t t2101 = GM_LD(uint16_t, (((uint8_t *)t2100) + 2));
                                                            uint64_t t2102 = ((uintptr_t)t2101) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2103;
                                                            GM_ST(void *, (uint8_t *)&t2103, (void *)(((uint8_t *)t2099 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2103 + 8, (uintptr_t)(t2102));
                                                            gm_b16_8 t2104 = GM_LD(gm_b16_8, ((uint8_t *)&t2103));
                                                            gm_f_copy_from_f7j6p05(t2094, t2104);
                                                            goto gm_lb9;
                                                        }
gm_lb112:;
                                                    }
                                                    {
                                                        {
                                                            uint8_t t2105 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t2106 = (uint8_t)(t2105 == ((uint8_t)97ULL));
                                                            if (!t2106) {
                                                                goto gm_lb113;
                                                            }
                                                            void * t2107 = F.l12;
                                                            uint32_t t2108 = GM_LD(uint32_t, (((uint8_t *)t2107) + 12));
                                                            uint64_t t2109 = (uint64_t)t2108;
                                                            F.l52 = t2109;
                                                            void * t2110 = F.l6;
                                                            void * t2111 = F.l12;
                                                            uint32_t t2112 = GM_LD(uint32_t, (((uint8_t *)t2111) + 4));
                                                            uint64_t t2113 = (uint64_t)t2112;
                                                            void * t2114 = gm_f_fat_pnqciib(t2110, t2113);
                                                            uint64_t t2115 = F.l52;
                                                            uint64_t t2116 = ((uintptr_t)t2115) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2117;
                                                            GM_ST(void *, (uint8_t *)&t2117, (void *)(((uint8_t *)t2114 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2117 + 8, (uintptr_t)(t2116));
                                                            void * t2118 = F.l6;
                                                            void * t2119 = F.l12;
                                                            uint32_t t2120 = GM_LD(uint32_t, (((uint8_t *)t2119) + 8));
                                                            uint64_t t2121 = (uint64_t)t2120;
                                                            void * t2122 = gm_f_fat_pnqciib(t2118, t2121);
                                                            uint64_t t2123 = F.l52;
                                                            uint64_t t2124 = ((uintptr_t)t2123) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2125;
                                                            GM_ST(void *, (uint8_t *)&t2125, (void *)(((uint8_t *)t2122 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2125 + 8, (uintptr_t)(t2124));
                                                            gm_b16_8 t2126 = GM_LD(gm_b16_8, ((uint8_t *)&t2125));
                                                            gm_f_copy_from_f7j6p05(t2117, t2126);
                                                            goto gm_lb9;
                                                        }
gm_lb113:;
                                                        {
                                                            uint8_t t2127 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t2128 = (uint8_t)(t2127 == ((uint8_t)98ULL));
                                                            if (!t2128) {
                                                                goto gm_lb114;
                                                            }
                                                            void * t2129 = F.l6;
                                                            void * t2130 = F.l12;
                                                            uint32_t t2131 = GM_LD(uint32_t, (((uint8_t *)t2130) + 4));
                                                            uint64_t t2132 = (uint64_t)t2131;
                                                            void * t2133 = gm_f_fat_pnqciib(t2129, t2132);
                                                            void * t2134 = F.l12;
                                                            uint32_t t2135 = GM_LD(uint32_t, (((uint8_t *)t2134) + 8));
                                                            uint64_t t2136 = ((uintptr_t)t2135) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2137;
                                                            GM_ST(void *, (uint8_t *)&t2137, (void *)(((uint8_t *)t2133 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2137 + 8, (uintptr_t)(t2136));
                                                            gm_f_fill_abmf5g5(t2137, ((uint8_t)0ULL));
                                                            goto gm_lb9;
                                                        }
gm_lb114:;
                                                        {
                                                            uint8_t t2138 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t2139 = (uint8_t)(t2138 == ((uint8_t)99ULL));
                                                            if (!t2139) {
                                                                goto gm_lb115;
                                                            }
                                                            void * t2140 = F.l0;
                                                            void * t2141 = F.l5;
                                                            void * t2142 = F.l7;
                                                            void * t2143 = F.l9;
                                                            uint64_t t2144 = gm_f_bc_pc_vubo137(t2142, t2143);
                                                            void * t2145 = F.l12;
                                                            uint32_t t2146 = GM_LD(uint32_t, (((uint8_t *)t2145) + 4));
                                                            void * t2147 = gm_f_vm_push_2g99aig((void *)NULL, cx, NULL, t2140, t2141, t2144, t2146);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            F.l119 = t2147;
                                                            uint8_t t2148 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l119)) != 0);
                                                            if (t2148) {
                                                                void * t2149 = GM_LD(void *, ((uint8_t *)&F.l119));
                                                                F.l118 = t2149;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t2150 = F.l118;
                                                            F.l5 = t2150;
                                                            void * t2151 = F.l5;
                                                            void * t2152 = GM_LD(void *, (((uint8_t *)t2151) + 16));
                                                            F.l6 = t2152;
                                                            void * t2153 = F.l5;
                                                            void * t2154 = GM_LD(void *, (((uint8_t *)t2153) + 8));
                                                            void * t2155 = GM_LD(void *, (((uint8_t *)t2154) + 16));
                                                            F.l7 = t2155;
                                                            void * t2156 = F.l7;
                                                            F.l9 = t2156;
                                                            goto gm_lb8;
                                                        }
gm_lb115:;
                                                        {
                                                            uint8_t t2157 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t2158 = (uint8_t)(t2157 == ((uint8_t)100ULL));
                                                            if (!t2158) {
                                                                goto gm_lb116;
                                                            }
                                                            void * t2159 = F.l6;
                                                            void * t2160 = F.l12;
                                                            uint32_t t2161 = GM_LD(uint32_t, (((uint8_t *)t2160) + 4));
                                                            uint64_t t2162 = GM_LD(uint64_t, (((uint8_t *)t2159) + (uintptr_t)t2161 * 8));
                                                            F.l53 = t2162;
                                                            void * t2163 = F.l5;
                                                            uint8_t t2164 = (uint8_t)(GM_LD(void *, ((uint8_t *)t2163)) != 0);
                                                            if (t2164) {
                                                                void * t2165 = GM_LD(void *, ((uint8_t *)t2163));
                                                                F.l54 = t2165;
                                                            } else {
                                                                void * t2166 = F.l5;
                                                                void * t2167 = GM_LD(void *, (((uint8_t *)t2166) + 8));
                                                                uint64_t t2168 = GM_LD(uint64_t, ((((uint8_t *)t2167) + 48) + 8));
                                                                uint8_t t2169 = (!(t2168 == ((uint64_t)0ULL)));
                                                                if (t2169) {
                                                                    void * t2170 = F.l0;
                                                                    void * t2171 = F.l5;
                                                                    void * t2172 = GM_LD(void *, (((uint8_t *)t2171) + 8));
                                                                    void * t2173 = F.l6;
                                                                    gm_b0_1 t2174 = gm_f_vm_drop_locals_63aeq2c((void *)NULL, cx, NULL, t2170, t2172, t2173);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                void * t2175 = F.l0;
                                                                void * t2176 = F.l5;
                                                                gm_b16_8 t2177 = GM_LD(gm_b16_8, (((uint8_t *)t2176) + 24));
                                                                uint64_t t2178 = F.l53;
                                                                gm_f_wr_word_npte9fs(t2175, t2177, t2178);
                                                                F.l11 = ((uint8_t)1);
                                                                goto gm_lb6;
                                                            }
                                                            {
                                                                {
                                                                    void * t2179 = F.l5;
                                                                    {
                                                                        {
                                                                            uint8_t t2180 = (uint8_t)(GM_LD(void *, (((uint8_t *)t2179) + 40)) != 0);
                                                                            if (t2180) {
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
                                                                    uint8_t t2181 = F.l120;
                                                                    if (!t2181) {
                                                                        goto gm_lb118;
                                                                    }
                                                                    void * t2182 = F.l5;
                                                                    uint32_t t2183 = GM_LD(uint32_t, (((uint8_t *)t2182) + 68));
                                                                    uint8_t t2184 = (!(t2183 == ((uint32_t)4294967295ULL)));
                                                                    if (!t2184) {
                                                                        goto gm_lb118;
                                                                    }
                                                                    void * t2185 = F.l5;
                                                                    void * t2186 = GM_LD(void *, (((uint8_t *)t2185) + 8));
                                                                    uint64_t t2187 = GM_LD(uint64_t, ((((uint8_t *)t2186) + 48) + 8));
                                                                    uint8_t t2188 = ((t2187 == ((uint64_t)0ULL)));
                                                                    if (!t2188) {
                                                                        goto gm_lb118;
                                                                    }
                                                                    void * t2189 = F.l54;
                                                                    void * t2190 = GM_LD(void *, (((uint8_t *)t2189) + 16));
                                                                    void * t2191 = F.l5;
                                                                    uint32_t t2192 = GM_LD(uint32_t, (((uint8_t *)t2191) + 68));
                                                                    uint64_t t2193 = F.l53;
                                                                    GM_ST(uint64_t, (((uint8_t *)t2190) + (uintptr_t)t2192 * 8), t2193);
                                                                    void * t2194 = F.l0;
                                                                    void * t2195 = F.l5;
                                                                    gm_f_vm_pop_3snfhib(t2194, t2195);
                                                                    void * t2196 = F.l54;
                                                                    void * t2197 = F.l54;
                                                                    uint64_t t2198 = GM_LD(uint64_t, (((uint8_t *)t2197) + 56));
                                                                    uint64_t t2199 = (uint64_t)((uint64_t)t2198 + (uint64_t)((uint64_t)1ULL));
                                                                    GM_ST(uint64_t, (((uint8_t *)t2196) + 56), t2199);
                                                                    void * t2200 = F.l54;
                                                                    F.l5 = t2200;
                                                                    goto gm_lb117;
                                                                }
gm_lb118:;
                                                                void * t2201 = F.l0;
                                                                void * t2202 = F.l5;
                                                                uint64_t t2203 = F.l53;
                                                                gm_f_vm_ret_ng182f0((void *)&F.l121, (void *)NULL, cx, NULL, t2201, t2202, ((uint8_t)1), t2203);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                uint8_t t2204 = (uint8_t)!((((uint8_t *)&F.l121))[0] != 0);
                                                                if (t2204) {
                                                                } else {
                                                                    gm_t76123gfet73g t2205 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&F.l121) + 8));
                                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2205);
                                                                    goto gm_fdone;
                                                                }
                                                                void * t2206 = GM_LD(void *, (((uint8_t *)&F.l121) + 8));
                                                                F.l5 = t2206;
                                                            }
gm_lb117:;
                                                            void * t2207 = F.l5;
                                                            void * t2208 = GM_LD(void *, (((uint8_t *)t2207) + 16));
                                                            F.l6 = t2208;
                                                            void * t2209 = F.l5;
                                                            void * t2210 = GM_LD(void *, (((uint8_t *)t2209) + 8));
                                                            void * t2211 = GM_LD(void *, (((uint8_t *)t2210) + 16));
                                                            F.l7 = t2211;
                                                            void * t2212 = F.l7;
                                                            void * t2213 = F.l5;
                                                            uint64_t t2214 = GM_LD(uint64_t, (((uint8_t *)t2213) + 56));
                                                            void * t2215 = gm_f_bc_at_91tc4br(t2212, t2214);
                                                            F.l9 = t2215;
                                                            goto gm_lb8;
                                                        }
gm_lb116:;
                                                        {
                                                            {
                                                                {
                                                                    uint8_t t2216 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t2217 = (uint8_t)(t2216 == ((uint8_t)101ULL));
                                                                    if (!t2217) {
                                                                        goto gm_lb124;
                                                                    }
                                                                    goto gm_lb123;
                                                                }
gm_lb124:;
                                                                {
                                                                    uint8_t t2218 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t2219 = (uint8_t)(t2218 == ((uint8_t)102ULL));
                                                                    if (!t2219) {
                                                                        goto gm_lb125;
                                                                    }
                                                                    goto gm_lb123;
                                                                }
gm_lb125:;
                                                                goto gm_lb122;
                                                            }
gm_lb123:;
                                                            void * t2220 = F.l12;
                                                            gm_t9qkh0rsooc8d t2221 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t2220));
                                                            uint8_t t2222 = GM_LD(uint8_t, (((uint8_t *)&t2221) + 0));
                                                            uint8_t t2223 = (uint8_t)((t2222 == ((uint8_t)102ULL)));
                                                            gm_t9qkh0rsooc8d t2224;
                                                            GM_ST(uint8_t, ((uint8_t *)&t2224 + 0), ((uint8_t)102ULL));
                                                            if (t2223) {
                                                                void * t2225 = F.l5;
                                                                gm_b16_8 t2226 = GM_LD(gm_b16_8, (((uint8_t *)t2225) + 24));
                                                                void * t2227 = F.l6;
                                                                void * t2228 = F.l12;
                                                                uint32_t t2229 = GM_LD(uint32_t, (((uint8_t *)t2228) + 4));
                                                                uint64_t t2230 = (uint64_t)t2229;
                                                                void * t2231 = gm_f_fat_pnqciib(t2227, t2230);
                                                                void * t2232 = F.l12;
                                                                uint32_t t2233 = GM_LD(uint32_t, (((uint8_t *)t2232) + 8));
                                                                uint64_t t2234 = ((uintptr_t)t2233) - (uintptr_t)((uint64_t)0ULL);
                                                                gm_b16_8 t2235;
                                                                GM_ST(void *, (uint8_t *)&t2235, (void *)(((uint8_t *)t2231 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                                GM_ST(uintptr_t, (uint8_t *)&t2235 + 8, (uintptr_t)(t2234));
                                                                gm_b16_8 t2236 = GM_LD(gm_b16_8, ((uint8_t *)&t2235));
                                                                gm_f_copy_from_f7j6p05(t2226, t2236);
                                                            }
                                                            void * t2237 = F.l5;
                                                            {
                                                                {
                                                                    uint8_t t2238 = (uint8_t)(GM_LD(void *, ((uint8_t *)t2237)) != 0);
                                                                    if (t2238) {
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
                                                            uint8_t t2239 = F.l122;
                                                            if (t2239) {
                                                                void * t2240 = F.l5;
                                                                void * t2241 = GM_LD(void *, (((uint8_t *)t2240) + 8));
                                                                uint64_t t2242 = GM_LD(uint64_t, ((((uint8_t *)t2241) + 48) + 8));
                                                                uint8_t t2243 = (!(t2242 == ((uint64_t)0ULL)));
                                                                if (t2243) {
                                                                    void * t2244 = F.l0;
                                                                    void * t2245 = F.l5;
                                                                    void * t2246 = GM_LD(void *, (((uint8_t *)t2245) + 8));
                                                                    void * t2247 = F.l6;
                                                                    gm_b0_1 t2248 = gm_f_vm_drop_locals_63aeq2c((void *)NULL, cx, NULL, t2244, t2246, t2247);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                F.l11 = ((uint8_t)1);
                                                                goto gm_lb6;
                                                            }
                                                            void * t2249 = F.l0;
                                                            void * t2250 = F.l5;
                                                            gm_f_vm_ret_ng182f0((void *)&F.l123, (void *)NULL, cx, NULL, t2249, t2250, ((uint8_t)0), ((uint64_t)0ULL));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            uint8_t t2251 = (uint8_t)!((((uint8_t *)&F.l123))[0] != 0);
                                                            if (t2251) {
                                                            } else {
                                                                gm_t76123gfet73g t2252 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&F.l123) + 8));
                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2252);
                                                                goto gm_fdone;
                                                            }
                                                            void * t2253 = GM_LD(void *, (((uint8_t *)&F.l123) + 8));
                                                            F.l5 = t2253;
                                                            void * t2254 = F.l5;
                                                            void * t2255 = GM_LD(void *, (((uint8_t *)t2254) + 16));
                                                            F.l6 = t2255;
                                                            void * t2256 = F.l5;
                                                            void * t2257 = GM_LD(void *, (((uint8_t *)t2256) + 8));
                                                            void * t2258 = GM_LD(void *, (((uint8_t *)t2257) + 16));
                                                            F.l7 = t2258;
                                                            void * t2259 = F.l7;
                                                            void * t2260 = F.l5;
                                                            uint64_t t2261 = GM_LD(uint64_t, (((uint8_t *)t2260) + 56));
                                                            void * t2262 = gm_f_bc_at_91tc4br(t2259, t2261);
                                                            F.l9 = t2262;
                                                            goto gm_lb8;
                                                        }
gm_lb122:;
                                                        {
                                                            {
                                                                {
                                                                    uint8_t t2263 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t2264 = (uint8_t)(t2263 == ((uint8_t)0ULL));
                                                                    if (!t2264) {
                                                                        goto gm_lb131;
                                                                    }
                                                                    goto gm_lb130;
                                                                }
gm_lb131:;
                                                                {
                                                                    uint8_t t2265 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t2266 = (uint8_t)(t2265 == ((uint8_t)1ULL));
                                                                    if (!t2266) {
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
                                                void * t2267 = F.l9;
                                                void * t2268 = gm_f_bc_at_91tc4br(t2267, ((uint64_t)1ULL));
                                                F.l9 = t2268;
                                            }
                                        }
gm_lb8:;
                                    }
                                }
                            }
gm_lb6:;
                        }
                        switch (gm_c_vm_run_j1mlbuk_2269(&F, env, cx, inst, gm_out)) {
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
        void * t2350 = F.l2;
        uint8_t t2351 = GM_LD(uint8_t, (((uint8_t *)t2350) + 160));
        if (t2351) {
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
                void * t2352 = GM_LD(void *, ((uint8_t *)&F.l1));
                uint64_t t2353 = GM_LD(uint64_t, ((((uint8_t *)t2352) + 136) + 8));
                uint8_t t2354 = ((t2353 == ((uint64_t)0ULL)));
                if (!t2354) {
                    goto gm_lb137;
                }
                uint32_t t2355 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 48));
                uint32_t t2356 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 8));
                uint8_t t2357 = ((t2355 == t2356));
                if (!t2357) {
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
        void * t2358 = F.l0;
        void * t2359 = GM_LD(void *, ((uint8_t *)&F.l1));
        uint32_t t2360 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 48));
        gm_tbl8il92l97ut t2361;
        GM_ST(uint32_t, (uint8_t *)&t2361 + 12, 0);
        GM_ST(void *, ((uint8_t *)&t2361 + 0), t2359);
        GM_ST(uint32_t, ((uint8_t *)&t2361 + 8), t2360);
        uint32_t t2362 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 8));
        gm_b16_8 t2363 = F.l3;
        gm_f_vm_return_qeo1dqj((void *)&(*(gm_tcfa6l7reoosn *)gm_out), (void *)NULL, cx, NULL, t2358, t2361, t2362, t2363);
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
